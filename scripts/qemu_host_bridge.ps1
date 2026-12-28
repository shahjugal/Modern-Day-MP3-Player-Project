# Connects to QEMU's UART1 TCP serial port to:
#   1) Sync the Windows host UTC clock + local timezone offset into the emulated ESP32-S3.
#   2) Optionally play the decoded 16-bit PCM stream ("PCM1" frames) via Windows winmm.dll.
param(
    [Parameter(Mandatory = $true)]
    [int]$Port,
    [switch]$NoAudio
)

$ErrorActionPreference = 'Stop'

$source = @'
using System;
using System.IO;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public sealed class QemuHostBridge : IDisposable {
    [StructLayout(LayoutKind.Sequential)]
    private struct WAVEFORMATEX {
        public ushort wFormatTag;
        public ushort nChannels;
        public uint nSamplesPerSec;
        public uint nAvgBytesPerSec;
        public ushort nBlockAlign;
        public ushort wBitsPerSample;
        public ushort cbSize;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct WAVEHDR {
        public IntPtr lpData;
        public uint dwBufferLength;
        public uint dwBytesRecorded;
        public IntPtr dwUser;
        public uint dwFlags;
        public uint dwLoops;
        public IntPtr lpNext;
        public IntPtr reserved;
    }

    [DllImport("winmm.dll")]
    private static extern int waveOutOpen(out IntPtr hWaveOut, int uDeviceID,
        ref WAVEFORMATEX lpFormat, IntPtr dwCallback, IntPtr dwInstance, uint fdwOpen);
    [DllImport("winmm.dll")]
    private static extern int waveOutPrepareHeader(IntPtr hWaveOut, IntPtr lpWaveOutHdr, uint uSize);
    [DllImport("winmm.dll")]
    private static extern int waveOutUnprepareHeader(IntPtr hWaveOut, IntPtr lpWaveOutHdr, uint uSize);
    [DllImport("winmm.dll")]
    private static extern int waveOutWrite(IntPtr hWaveOut, IntPtr lpWaveOutHdr, uint uSize);
    [DllImport("winmm.dll")]
    private static extern int waveOutReset(IntPtr hWaveOut);
    [DllImport("winmm.dll")]
    private static extern int waveOutClose(IntPtr hWaveOut);

    private const uint WHDR_DONE = 0x00000001;
    private const uint WHDR_PREPARED = 0x00000002;
    private const int WAVE_MAPPER = -1;
    private const int SlotCount = 16;

    private IntPtr _waveOut = IntPtr.Zero;
    private uint _curRate = 0;
    private ushort _curChannels = 0;
    private readonly IntPtr[] _hdrPtrs = new IntPtr[SlotCount];
    private readonly IntPtr[] _bufPtrs = new IntPtr[SlotCount];
    private readonly int[] _bufCaps = new int[SlotCount];
    private int _nextSlot = 0;
    private readonly uint _hdrSize = (uint)Marshal.SizeOf(typeof(WAVEHDR));

    private void CloseWaveOut() {
        if (_waveOut == IntPtr.Zero) return;
        waveOutReset(_waveOut);
        for (int i = 0; i < SlotCount; i++) {
            if (_hdrPtrs[i] != IntPtr.Zero) {
                WAVEHDR h = Marshal.PtrToStructure<WAVEHDR>(_hdrPtrs[i]);
                if ((h.dwFlags & WHDR_PREPARED) != 0) {
                    waveOutUnprepareHeader(_waveOut, _hdrPtrs[i], _hdrSize);
                }
                Marshal.FreeHGlobal(_hdrPtrs[i]);
                _hdrPtrs[i] = IntPtr.Zero;
            }
            if (_bufPtrs[i] != IntPtr.Zero) {
                Marshal.FreeHGlobal(_bufPtrs[i]);
                _bufPtrs[i] = IntPtr.Zero;
                _bufCaps[i] = 0;
            }
        }
        waveOutClose(_waveOut);
        _waveOut = IntPtr.Zero;
        _curRate = 0;
        _curChannels = 0;
    }

    private bool EnsureWaveOut(uint sampleRate, ushort channels) {
        if (_waveOut != IntPtr.Zero && _curRate == sampleRate && _curChannels == channels) {
            return true;
        }
        CloseWaveOut();
        WAVEFORMATEX fmt = new WAVEFORMATEX();
        fmt.wFormatTag = 1; // WAVE_FORMAT_PCM
        fmt.nChannels = channels;
        fmt.nSamplesPerSec = sampleRate;
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = (ushort)(channels * 2);
        fmt.nAvgBytesPerSec = sampleRate * fmt.nBlockAlign;
        fmt.cbSize = 0;
        IntPtr h;
        if (waveOutOpen(out h, WAVE_MAPPER, ref fmt, IntPtr.Zero, IntPtr.Zero, 0) != 0) {
            return false;
        }
        _waveOut = h;
        _curRate = sampleRate;
        _curChannels = channels;
        _nextSlot = 0;
        return true;
    }

    private void QueuePcm(byte[] data, int count) {
        if (_waveOut == IntPtr.Zero || count <= 0) return;
        int slot = _nextSlot;
        _nextSlot = (_nextSlot + 1) % SlotCount;
        // Wait briefly if this slot is still playing (bounded to prevent hanging).
        if (_hdrPtrs[slot] != IntPtr.Zero) {
            for (int w = 0; w < 60; w++) {
                WAVEHDR cur = Marshal.PtrToStructure<WAVEHDR>(_hdrPtrs[slot]);
                if ((cur.dwFlags & WHDR_DONE) != 0) break;
                Thread.Sleep(2);
            }
            WAVEHDR done = Marshal.PtrToStructure<WAVEHDR>(_hdrPtrs[slot]);
            if ((done.dwFlags & WHDR_PREPARED) != 0) {
                waveOutUnprepareHeader(_waveOut, _hdrPtrs[slot], _hdrSize);
            }
        } else {
            _hdrPtrs[slot] = Marshal.AllocHGlobal((int)_hdrSize);
        }
        if (_bufCaps[slot] < count) {
            if (_bufPtrs[slot] != IntPtr.Zero) Marshal.FreeHGlobal(_bufPtrs[slot]);
            _bufPtrs[slot] = Marshal.AllocHGlobal(count);
            _bufCaps[slot] = count;
        }
        Marshal.Copy(data, 0, _bufPtrs[slot], count);
        WAVEHDR hdr = new WAVEHDR();
        hdr.lpData = _bufPtrs[slot];
        hdr.dwBufferLength = (uint)count;
        Marshal.StructureToPtr(hdr, _hdrPtrs[slot], false);
        if (waveOutPrepareHeader(_waveOut, _hdrPtrs[slot], _hdrSize) == 0) {
            waveOutWrite(_waveOut, _hdrPtrs[slot], _hdrSize);
        }
    }

    private static bool ReadExact(NetworkStream ns, byte[] buf, int offset, int count) {
        int total = 0;
        while (total < count) {
            int n = ns.Read(buf, offset + total, count - total);
            if (n <= 0) return false;
            total += n;
        }
        return true;
    }

    public static void Run(int port, bool enableAudio) {
        TcpClient client = null;
        DateTime deadline = DateTime.UtcNow.AddSeconds(15);
        while (DateTime.UtcNow < deadline) {
            try {
                TcpClient probe = new TcpClient();
                IAsyncResult ar = probe.BeginConnect("127.0.0.1", port, null, null);
                if (ar.AsyncWaitHandle.WaitOne(250) && probe.Connected) {
                    probe.EndConnect(ar);
                    probe.NoDelay = true;
                    client = probe;
                    break;
                }
                probe.Close();
            } catch {
                // Retry until QEMU binds UART1 TCP port.
            }
            Thread.Sleep(150);
        }
        if (client == null) return;
        using (client)
        using (NetworkStream ns = client.GetStream())
        using (QemuHostBridge player = new QemuHostBridge()) {
            ns.ReadTimeout = 500;
            bool timeAcked = false;
            bool audAcked = false;
            long lastSendTicks = 0;
            int tzMin = (int)Math.Round(TimeZoneInfo.Local.GetUtcOffset(DateTimeOffset.Now).TotalMinutes);

            Action sendHandshake = () => {
                long epoch = DateTimeOffset.UtcNow.ToUnixTimeSeconds();
                string msg = "";
                if (!timeAcked) msg += "TIME=" + epoch + " TZ=" + tzMin + "\n";
                if (!audAcked) msg += "AUD=" + (enableAudio ? "1" : "0") + "\n";
                if (msg.Length == 0) return;
                byte[] bytes = Encoding.ASCII.GetBytes(msg);
                ns.Write(bytes, 0, bytes.Length);
                ns.Flush();
                lastSendTicks = Environment.TickCount;
            };

            string logPath = Path.Combine(Path.GetTempPath(), "qemu_host_bridge.log");
            Action<string> log = (s) => {
                try { File.AppendAllText(logPath, DateTime.Now.ToString("HH:mm:ss.fff ") + s + "\r\n"); } catch {}
            };
            try { File.WriteAllText(logPath, ""); } catch {}
            log("Connected port=" + port + " enableAudio=" + enableAudio);

            byte[] pcmMagic = new byte[] { (byte)'P', (byte)'C', (byte)'M', (byte)'1' };
            int pcmMatch = 0;
            StringBuilder ctrlBuf = new StringBuilder(32);
            byte[] buf = new byte[4096];
            byte[] rest = new byte[8];
            byte[] pcm = new byte[4096];
            int pcmFrames = 0;
            bool waveWarned = false;

            try {
                sendHandshake();
                while (true) {
                    if ((!timeAcked || !audAcked) &&
                        unchecked(Environment.TickCount - (int)lastSendTicks) >= 1000) {
                        sendHandshake();
                    }
                    int n = 0;
                    try {
                        n = ns.Read(buf, 0, buf.Length);
                    } catch (IOException) {
                        // ReadTimeout: retry handshake if firmware hasn't acked yet.
                        continue;
                    }
                    if (n <= 0) break;

                    for (int i = 0; i < n; i++) {
                        byte b = buf[i];
                        if (b == pcmMagic[pcmMatch]) {
                            pcmMatch++;
                            if (pcmMatch == 4) {
                                pcmMatch = 0;
                                ctrlBuf.Clear();
                                ns.ReadTimeout = 5000;
                                int avail = n - (i + 1);
                                int needRest = 8;
                                int copiedRest = Math.Min(avail, needRest);
                                if (copiedRest > 0) Array.Copy(buf, i + 1, rest, 0, copiedRest);
                                i += copiedRest;
                                if (copiedRest < needRest && !ReadExact(ns, rest, copiedRest, needRest - copiedRest)) {
                                    return;
                                }
                                uint rate = BitConverter.ToUInt32(rest, 0);
                                ushort ch = BitConverter.ToUInt16(rest, 4);
                                ushort len = BitConverter.ToUInt16(rest, 6);
                                if (rate < 8000 || rate > 96000 || ch < 1 || ch > 2 || len == 0 || len > 8192) {
                                    continue;
                                }
                                if (pcm.Length < len) pcm = new byte[len];
                                int availPcm = n - (i + 1);
                                int copiedPcm = Math.Min(availPcm, len);
                                if (copiedPcm > 0) Array.Copy(buf, i + 1, pcm, 0, copiedPcm);
                                i += copiedPcm;
                                if (copiedPcm < len && !ReadExact(ns, pcm, copiedPcm, len - copiedPcm)) {
                                    return;
                                }
                                ns.ReadTimeout = 500;
                                audAcked = true;
                                if (enableAudio) {
                                    if (player.EnsureWaveOut(rate, ch)) {
                                        player.QueuePcm(pcm, len);
                                        pcmFrames++;
                                        if (pcmFrames == 1) {
                                            log("First PCM1 frame played: " + rate + "Hz " + ch + "ch " + len + "B");
                                        }
                                    } else if (!waveWarned) {
                                        waveWarned = true;
                                        log("waveOutOpen failed for " + rate + "Hz " + ch + "ch");
                                    }
                                }
                            }
                            continue;
                        }
                        pcmMatch = (b == pcmMagic[0]) ? 1 : 0;

                        if (b == (byte)'\n' || b == (byte)'\r') {
                            if (ctrlBuf.Length > 0) {
                                string line = ctrlBuf.ToString();
                                ctrlBuf.Clear();
                                if (line == "RDY1") {
                                    timeAcked = false;
                                    audAcked = false;
                                    log("Got RDY1 (re-sending handshake)");
                                    sendHandshake();
                                } else if (line == "OKT1") {
                                    timeAcked = true;
                                    log("Got OKT1 (clock synced)");
                                } else if (line == "OKA1") {
                                    audAcked = true;
                                    log("Got OKA1 (PCM stream enabled)");
                                } else if (line == "OKA0") {
                                    audAcked = true;
                                    log("Got OKA0 (PCM stream disabled)");
                                }
                            }
                        } else if (b >= 32 && b < 127 && ctrlBuf.Length < 32) {
                            ctrlBuf.Append((char)b);
                        }
                    }
                    if (!enableAudio && timeAcked && audAcked) {
                        log("Clock synced (-NoAudio); exiting");
                        return;
                    }
                }
            } catch (Exception ex) {
                log("Bridge exit: " + ex.Message);
            }
        }
    }

    public void Dispose() {
        CloseWaveOut();
    }
}
'@

Add-Type -TypeDefinition $source -Language CSharp
[QemuHostBridge]::Run($Port, (-not $NoAudio))
