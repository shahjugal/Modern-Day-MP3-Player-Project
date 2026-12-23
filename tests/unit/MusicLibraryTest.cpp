#include "application/music/Id3Parser.hpp"
#include "application/music/MusicLibraryService.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace player::core {
namespace {

using platform::StorageEntry;
using platform::StorageError;
using platform::StorageInfo;

std::vector<uint8_t> ToBytes(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

void AppendBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>(v & 0xFFU));
}

void AppendSynchsafe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 21U) & 0x7FU));
    out.push_back(static_cast<uint8_t>((v >> 14U) & 0x7FU));
    out.push_back(static_cast<uint8_t>((v >> 7U) & 0x7FU));
    out.push_back(static_cast<uint8_t>(v & 0x7FU));
}

void AppendFrame(std::vector<uint8_t>& body, uint8_t major, const char id[4],
                 const std::vector<uint8_t>& payload, uint8_t flags1 = 0) {
    body.insert(body.end(), id, id + 4);
    if (major == 4) {
        AppendSynchsafe32(body, static_cast<uint32_t>(payload.size()));
    } else {
        AppendBe32(body, static_cast<uint32_t>(payload.size()));
    }
    body.push_back(0);
    body.push_back(flags1);
    body.insert(body.end(), payload.begin(), payload.end());
}

std::vector<uint8_t> TextPayloadLatin1(const std::string& s) {
    std::vector<uint8_t> p{0};
    p.insert(p.end(), s.begin(), s.end());
    return p;
}

std::vector<uint8_t> TextPayloadUtf8(const std::string& s) {
    std::vector<uint8_t> p{3};
    p.insert(p.end(), s.begin(), s.end());
    return p;
}

std::vector<uint8_t> TextPayloadUtf16LeBom(const std::u16string& s) {
    std::vector<uint8_t> p{1, 0xFF, 0xFE};
    for (char16_t ch : s) {
        p.push_back(static_cast<uint8_t>(ch & 0xFFU));
        p.push_back(static_cast<uint8_t>((ch >> 8U) & 0xFFU));
    }
    return p;
}

std::vector<uint8_t> WrapId3v2(uint8_t major, const std::vector<uint8_t>& body,
                               uint8_t header_flags = 0) {
    std::vector<uint8_t> out{'I', 'D', '3', major, 0, header_flags};
    AppendSynchsafe32(out, static_cast<uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

std::vector<uint8_t> MakeId3v1(const std::string& title, const std::string& artist,
                               const std::string& album, const std::string& year,
                               uint8_t track_num, uint8_t genre_idx) {
    std::vector<uint8_t> tag(128, 0);
    tag[0] = 'T';
    tag[1] = 'A';
    tag[2] = 'G';
    std::copy_n(title.begin(), std::min<std::size_t>(30, title.size()), tag.begin() + 3);
    std::copy_n(artist.begin(), std::min<std::size_t>(30, artist.size()), tag.begin() + 33);
    std::copy_n(album.begin(), std::min<std::size_t>(30, album.size()), tag.begin() + 63);
    std::copy_n(year.begin(), std::min<std::size_t>(4, year.size()), tag.begin() + 93);
    tag[125] = 0;
    tag[126] = track_num;
    tag[127] = genre_idx;
    return tag;
}

// Builds valid MPEG1 Layer III, 128 kbps, 44100 Hz CBR frames (417 bytes each, no padding).
std::vector<uint8_t> MakeCbrMp3Frames(std::size_t frame_count) {
    std::vector<uint8_t> out(frame_count * 417U, 0);
    for (std::size_t i = 0; i < frame_count; ++i) {
        std::size_t off = i * 417U;
        out[off] = 0xFF;
        out[off + 1] = 0xFB;  // MPEG1, Layer III, no CRC
        out[off + 2] = 0x90;  // 128 kbps, 44100 Hz, no padding
        out[off + 3] = 0x00;
    }
    return out;
}

class FakeInternalStorage final : public platform::IInternalStorage {
public:
    StorageError write_error = StorageError::Ok;
    std::unordered_map<std::string, std::vector<uint8_t>> files;

    StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                          std::size_t max_bytes) const override {
        out.clear();
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (it->second.size() > max_bytes) return StorageError::TooLarge;
        out = it->second;
        return StorageError::Ok;
    }

    StorageError WriteFileAtomic(const std::string& path,
                                 const std::vector<uint8_t>& data) override {
        if (write_error != StorageError::Ok) return write_error;
        files[path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& path) const override { return files.count(path) > 0; }
    StorageError RemoveFile(const std::string& path) override {
        return files.erase(path) > 0 ? StorageError::Ok : StorageError::NotFound;
    }
    StorageError ListDirectory(const std::string&, std::vector<StorageEntry>& out) const override {
        out.clear();
        return StorageError::Ok;
    }
    StorageError EnsureDirectory(const std::string&) override { return StorageError::Ok; }
    StorageInfo GetInfo() const override {
        return StorageInfo{true, false, false, 16 * 1024 * 1024, 0};
    }
};

class FakeRemovableStorage final : public platform::IRemovableStorage {
public:
    bool mounted = true;
    std::unordered_map<std::string, std::vector<uint8_t>> files;

    StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                          std::size_t max_bytes) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (it->second.size() > max_bytes) return StorageError::TooLarge;
        out = it->second;
        return StorageError::Ok;
    }

    StorageError ReadFileRange(const std::string& path, uint64_t offset, std::vector<uint8_t>& out,
                               std::size_t max_bytes) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (offset >= it->second.size() || max_bytes == 0) return StorageError::Ok;
        const std::size_t count = static_cast<std::size_t>(
            std::min<uint64_t>(it->second.size() - offset, max_bytes));
        out.assign(it->second.begin() + static_cast<std::ptrdiff_t>(offset),
                   it->second.begin() + static_cast<std::ptrdiff_t>(offset + count));
        return StorageError::Ok;
    }

    StorageError OpenReadStream(const std::string&,
                                std::unique_ptr<platform::IByteStream>& out) const override {
        out.reset();
        return mounted ? StorageError::IoError : StorageError::NotPresent;
    }

    StorageError WriteFileAtomic(const std::string& path,
                                 const std::vector<uint8_t>& data) override {
        if (!mounted) return StorageError::NotPresent;
        files[path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& path) const override { return mounted && files.count(path) > 0; }
    StorageError RemoveFile(const std::string& path) override {
        if (!mounted) return StorageError::NotPresent;
        return files.erase(path) > 0 ? StorageError::Ok : StorageError::NotFound;
    }

    StorageError ListDirectory(const std::string& dir,
                               std::vector<StorageEntry>& out) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const std::string prefix = dir.empty() ? "" : (dir + "/");
        std::set<std::string> seen_dirs;
        bool found_any = false;
        for (const auto& kv : files) {
            if (!prefix.empty() && kv.first.compare(0, prefix.size(), prefix) != 0) continue;
            found_any = true;
            const std::string rest = kv.first.substr(prefix.size());
            const std::size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                out.push_back(StorageEntry{rest, kv.first, false, kv.second.size()});
                continue;
            }
            const std::string child = rest.substr(0, slash);
            if (seen_dirs.insert(child).second) {
                out.push_back(StorageEntry{child, prefix + child, true, 0});
            }
        }
        if (!found_any) return StorageError::NotFound;
        std::sort(out.begin(), out.end(),
                  [](const StorageEntry& a, const StorageEntry& b) { return a.name < b.name; });
        return StorageError::Ok;
    }

    StorageError EnsureDirectory(const std::string&) override {
        return mounted ? StorageError::Ok : StorageError::NotPresent;
    }

    StorageInfo GetInfo() const override {
        return StorageInfo{mounted, false, false, 64ULL * 1024 * 1024 * 1024, 0};
    }
};

TEST(MusicLibraryTest, ParsesId3v23Latin1Utf16AndSkipsLargeApic) {
    FakeRemovableStorage sd;
    std::vector<uint8_t> body;
    // Giant 128 KB APIC frame before text frames must be skipped without hiding TIT2/TPE1.
    AppendFrame(body, 3, "APIC", std::vector<uint8_t>(128 * 1024, 0xAB));
    AppendFrame(body, 3, "TIT2", TextPayloadUtf16LeBom(u"Caf\u00E9 Nights"));
    AppendFrame(body, 3, "TPE1", TextPayloadLatin1("Daft Punk"));
    AppendFrame(body, 3, "TALB", TextPayloadLatin1("Discovery"));
    AppendFrame(body, 3, "TCON", TextPayloadLatin1("(17)Electronic"));
    AppendFrame(body, 3, "TRCK", TextPayloadLatin1("2/14"));
    AppendFrame(body, 3, "TYER", TextPayloadLatin1("2001"));
    AppendFrame(body, 3, "TLEN", TextPayloadLatin1("185000"));
    auto mp3 = WrapId3v2(3, body);
    sd.files["Music/cafe.mp3"] = mp3;

    ParsedTrackTags tags;
    ASSERT_TRUE(Id3Parser::ParseFile(sd, "Music/cafe.mp3", mp3.size(), tags));
    EXPECT_TRUE(tags.has_id3v2);
    EXPECT_TRUE(tags.has_embedded_art);
    EXPECT_EQ(tags.embedded_art_size, 128u * 1024u);
    EXPECT_EQ(tags.title, "Caf\xC3\xA9 Nights");
    EXPECT_EQ(tags.artist, "Daft Punk");
    EXPECT_EQ(tags.album, "Discovery");
    EXPECT_EQ(tags.genre, "Electronic");
    EXPECT_EQ(tags.track_number, 2u);
    EXPECT_EQ(tags.year, 2001u);
    EXPECT_EQ(tags.duration_ms, 185000u);
}

TEST(MusicLibraryTest, ParsesId3v24Utf8WithUnsyncAndGenreIndex) {
    FakeRemovableStorage sd;
    std::vector<uint8_t> body;
    AppendFrame(body, 4, "TIT2", TextPayloadUtf8("Midnight Drive"));
    AppendFrame(body, 4, "TPE1", TextPayloadUtf8("Kavinsky"));
    AppendFrame(body, 4, "TALB", TextPayloadUtf8("OutRun"));
    AppendFrame(body, 4, "TCON", TextPayloadUtf8("(17)"));
    AppendFrame(body, 4, "TDRC", TextPayloadUtf8("2013-02-22"));
    AppendFrame(body, 4, "TRCK", TextPayloadUtf8("3/13"));
    auto mp3 = WrapId3v2(4, body);
    // Append real 128 kbps CBR frames so duration estimates cleanly when TLEN is omitted.
    const auto audio = MakeCbrMp3Frames(20);
    mp3.insert(mp3.end(), audio.begin(), audio.end());
    sd.files["Music/drive.mp3"] = mp3;

    ParsedTrackTags tags;
    ASSERT_TRUE(Id3Parser::ParseFile(sd, "Music/drive.mp3", mp3.size(), tags));
    EXPECT_EQ(tags.title, "Midnight Drive");
    EXPECT_EQ(tags.artist, "Kavinsky");
    EXPECT_EQ(tags.album, "OutRun");
    EXPECT_EQ(tags.genre, "Rock");
    EXPECT_EQ(tags.year, 2013u);
    EXPECT_EQ(tags.track_number, 3u);
    // 20 * 417 = 8340 bytes @ 128 kbps -> ~521 ms.
    EXPECT_NEAR(tags.duration_ms, 521u, 10u);
}

TEST(MusicLibraryTest, FallsBackToId3v1ThenFilenameAndHandlesCorruptHeaders) {
    FakeRemovableStorage sd;
    auto mp3_v1 = MakeCbrMp3Frames(10);
    const auto v1 = MakeId3v1("Oldie Track", "Classic Band", "Greatest Hits", "1998", 5, 13);
    mp3_v1.insert(mp3_v1.end(), v1.begin(), v1.end());
    sd.files["Music/oldie.mp3"] = mp3_v1;

    ParsedTrackTags tags_v1;
    ASSERT_TRUE(Id3Parser::ParseFile(sd, "Music/oldie.mp3", mp3_v1.size(), tags_v1));
    EXPECT_FALSE(tags_v1.has_id3v2);
    EXPECT_TRUE(tags_v1.has_id3v1);
    EXPECT_EQ(tags_v1.title, "Oldie Track");
    EXPECT_EQ(tags_v1.artist, "Classic Band");
    EXPECT_EQ(tags_v1.album, "Greatest Hits");
    EXPECT_EQ(tags_v1.year, 1998u);
    EXPECT_EQ(tags_v1.track_number, 5u);
    EXPECT_EQ(tags_v1.genre, "Pop");

    // Corrupt synchsafe ID3 header + garbage bytes must not crash and must fall back cleanly.
    const std::vector<uint8_t> corrupt{'I', 'D', '3', 3, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0x12};
    sd.files["Music/My Fallback Song.mp3"] = corrupt;
    ParsedTrackTags tags_fb;
    ASSERT_TRUE(Id3Parser::ParseFile(sd, "Music/My Fallback Song.mp3", corrupt.size(), tags_fb));
    EXPECT_EQ(tags_fb.title, "My Fallback Song");
    EXPECT_EQ(tags_fb.artist, "Unknown Artist");
    EXPECT_EQ(tags_fb.album, "Unknown Album");
}

TEST(MusicLibraryTest, ScansRecursivelyDetectsSidecarsAndReloadsCache) {
    FakeRemovableStorage sd;
    FakeInternalStorage internal;

    std::vector<uint8_t> b1;
    AppendFrame(b1, 3, "TIT2", TextPayloadLatin1("Alpha"));
    AppendFrame(b1, 3, "TPE1", TextPayloadLatin1("Artist A"));
    AppendFrame(b1, 3, "TALB", TextPayloadLatin1("Album One"));
    AppendFrame(b1, 3, "TCON", TextPayloadLatin1("Synthwave"));
    sd.files["Music/Artist A/Album One/alpha.MP3"] = WrapId3v2(3, b1);
    sd.files["Music/Artist A/Album One/alpha.gif"] = ToBytes("GIF89a");
    sd.files["Music/Artist A/Album One/cover.gif"] = ToBytes("GIF89a");
    sd.files["Music/Artist A/Album One/cover.jpg"] = ToBytes("JPG");

    std::vector<uint8_t> b2;
    AppendFrame(b2, 3, "TIT2", TextPayloadLatin1("Beta"));
    AppendFrame(b2, 3, "TPE1", TextPayloadLatin1("Artist A"));
    AppendFrame(b2, 3, "TALB", TextPayloadLatin1("Album One"));
    AppendFrame(b2, 3, "TCON", TextPayloadLatin1("Synthwave"));
    sd.files["Music/Artist A/Album One/beta.mp3"] = WrapId3v2(3, b2);
    sd.files["Music/Artist A/Album One/.DS_Store"] = ToBytes("junk");
    sd.files["Music/Artist A/Album One/._hidden.mp3"] = ToBytes("junk");
    sd.files["Music/Artist A/Album One/Thumbs.db"] = ToBytes("junk");

    MusicLibraryService scanner(sd, internal);
    ASSERT_EQ(scanner.ScanAndRebuildCache(), LibraryStatus::Ok);
    ASSERT_EQ(scanner.ListAllSongs().size(), 2u);
    EXPECT_TRUE(internal.Exists(MusicLibraryService::kCachePath));

    EXPECT_EQ(scanner.ListAllSongs()[0].gif_path, "Music/Artist A/Album One/alpha.gif");
    EXPECT_EQ(scanner.ListAllSongs()[1].gif_path, "Music/Artist A/Album One/cover.gif");
    EXPECT_EQ(scanner.ListAllSongs()[0].cover_path, "Music/Artist A/Album One/cover.jpg");
    EXPECT_EQ(scanner.ListAlbums().size(), 1u);
    EXPECT_EQ(scanner.ListArtists().size(), 1u);
    EXPECT_EQ(scanner.ListGenres().size(), 1u);

    // Reload from cache in a fresh service instance.
    MusicLibraryService reloaded(sd, internal);
    ASSERT_EQ(reloaded.Load(), LibraryStatus::LoadedFromCache);
    ASSERT_EQ(reloaded.ListAllSongs().size(), 2u);
    EXPECT_EQ(reloaded.ListAllSongs()[0].title, "Alpha");
    EXPECT_EQ(reloaded.ListAllSongs()[1].title, "Beta");

    // Corrupted cache reports CacheCorrupted safely without crashing.
    internal.files[MusicLibraryService::kCachePath] = ToBytes("NOT_A_VALID_CACHE");
    MusicLibraryService broken(sd, internal);
    EXPECT_EQ(broken.Load(), LibraryStatus::CacheCorrupted);
    EXPECT_TRUE(broken.ListAllSongs().empty());
}

TEST(MusicLibraryTest, PersistsPlaylistsRatingsAndRecentCapAcrossSdUnmount) {
    FakeRemovableStorage sd;
    FakeInternalStorage internal;

    for (int i = 1; i <= 55; ++i) {
        const std::string path = "Music/track_" + std::to_string(i) + ".mp3";
        std::vector<uint8_t> body;
        AppendFrame(body, 3, "TIT2", TextPayloadLatin1("Song " + std::to_string(i)));
        sd.files[path] = WrapId3v2(3, body);
    }

    MusicLibraryService lib(sd, internal);
    ASSERT_EQ(lib.ScanAndRebuildCache(), LibraryStatus::Ok);
    ASSERT_EQ(lib.ListAllSongs().size(), 55u);

    const uint32_t t1 = lib.ListAllSongs()[0].id;
    const uint32_t t2 = lib.ListAllSongs()[1].id;

    uint32_t pl_id = 0;
    ASSERT_TRUE(lib.CreatePlaylist("Gym | Mix \\ 1", pl_id));
    ASSERT_TRUE(lib.AddTrackToPlaylist(pl_id, t1));
    ASSERT_TRUE(lib.AddTrackToPlaylist(pl_id, t2));
    ASSERT_TRUE(lib.MoveTrackInPlaylist(pl_id, 1, 0));
    ASSERT_TRUE(lib.RenamePlaylist(pl_id, "Cardio | Mix"));
    ASSERT_EQ(lib.SetRating(t1, 9), StorageError::Ok);  // Clamps to 5.
    EXPECT_EQ(lib.GetRating(t1), 5u);

    for (const Track& t : lib.ListAllSongs()) {
        ASSERT_EQ(lib.RecordPlayed(t.id), StorageError::Ok);
    }
    const uint32_t last_played_id = lib.ListAllSongs().back().id;
    // Re-playing an older track promotes it to index 0 without duplicating.
    ASSERT_EQ(lib.RecordPlayed(t1), StorageError::Ok);

    // Unmount SD and reload in a fresh instance: cache + user state survive intact.
    sd.mounted = false;
    MusicLibraryService offline(sd, internal);
    ASSERT_EQ(offline.Load(), LibraryStatus::LoadedFromCache);
    EXPECT_EQ(offline.ScanAndRebuildCache(), LibraryStatus::SdNotPresent);
    EXPECT_EQ(offline.ListAllSongs().size(), 55u);
    EXPECT_EQ(offline.GetRating(t1), 5u);

    const auto recent = offline.ListRecentlyPlayed();
    ASSERT_EQ(recent.size(), MusicLibraryService::kMaxRecentPlayed);
    EXPECT_EQ(recent[0].id, t1);
    EXPECT_EQ(recent[1].id, last_played_id);

    const Playlist* pl = offline.FindPlaylist(pl_id);
    ASSERT_NE(pl, nullptr);
    EXPECT_EQ(pl->name, "Cardio | Mix");
    ASSERT_EQ(pl->track_ids.size(), 2u);
    EXPECT_EQ(pl->track_ids[0], t2);
    EXPECT_EQ(pl->track_ids[1], t1);

    ASSERT_TRUE(offline.RemoveTrackFromPlaylist(pl_id, t2));
    ASSERT_TRUE(offline.DeletePlaylist(pl_id));
    EXPECT_EQ(offline.FindPlaylist(pl_id), nullptr);
}

TEST(MusicLibraryTest, ClearCacheRemovesIndexWhilePreservingPlaylistsAndRatings) {
    FakeRemovableStorage sd;
    FakeInternalStorage internal;
    std::vector<uint8_t> body;
    AppendFrame(body, 3, "TIT2", TextPayloadLatin1("Keep State"));
    sd.files["Music/keep.mp3"] = WrapId3v2(3, body);

    MusicLibraryService lib(sd, internal);
    ASSERT_EQ(lib.ScanAndRebuildCache(), LibraryStatus::Ok);
    ASSERT_TRUE(internal.Exists(MusicLibraryService::kCachePath));
    const uint32_t track_id = lib.ListAllSongs()[0].id;
    uint32_t pl_id = 0;
    ASSERT_TRUE(lib.CreatePlaylist("KeepMe", pl_id));
    ASSERT_TRUE(lib.AddTrackToPlaylist(pl_id, track_id));
    ASSERT_EQ(lib.SetRating(track_id, 4), StorageError::Ok);

    ASSERT_EQ(lib.ClearCache(), StorageError::Ok);
    EXPECT_FALSE(internal.Exists(MusicLibraryService::kCachePath));
    EXPECT_EQ(lib.ClearCache(), StorageError::Ok);  // Idempotent when already empty.
    EXPECT_TRUE(internal.Exists(MusicLibraryService::kPlaylistsPath));
    EXPECT_TRUE(internal.Exists(MusicLibraryService::kLibraryStatePath));

    MusicLibraryService reloaded(sd, internal);
    EXPECT_EQ(reloaded.Load(), LibraryStatus::CacheNotFound);
    ASSERT_NE(reloaded.FindPlaylist(pl_id), nullptr);
    EXPECT_EQ(reloaded.GetRating(track_id), 4u);
    EXPECT_EQ(reloaded.ScanAndRebuildCache(), LibraryStatus::Ok);
    EXPECT_TRUE(internal.Exists(MusicLibraryService::kCachePath));
}

}  // namespace
}  // namespace player::core
