#include "platform/windows_clipboard.h"

#include "core/log.h"
#include "core/store.h"
#include "platform/windows_actions.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <dpapi.h>
#include <objbase.h>
#include <shlobj_core.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <initializer_list>
#include <utility>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;

constexpr const wchar_t* indexFile = L"index.bin";
constexpr const wchar_t* clipEnding = L".clip";
// Longer texts have a file of their own, so that little is written with each copy.
constexpr size_t shortText = 2048;
constexpr size_t longestText = 4 * 1024 * 1024; // letters
constexpr uint64_t largestPicture = 250'000'000; // points

std::mutex asideMutex;
DWORD asideNumber = 0; // of the clipboard when it was Glint's own the last time

std::optional<std::string> converted(std::string_view content, bool protect) {
    DATA_BLOB from{static_cast<DWORD>(content.size()), reinterpret_cast<BYTE*>(const_cast<char*>(content.data()))}, to{};
    if (!(protect ? CryptProtectData(&from, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to)
                  : CryptUnprotectData(&from, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to)))
        return std::nullopt;
    std::string result(reinterpret_cast<const char*>(to.pbData), to.cbData);
    SecureZeroMemory(to.pbData, to.cbData);
    LocalFree(to.pbData);
    return result;
}

bool writeProtected(const std::filesystem::path& file, std::string_view content) {
    const auto made = converted(content, true);
    return made && replaceFile(file, *made);
}

std::wstring smallLetters(std::string_view text) {
    std::wstring wide = toWide(text);
    if (!wide.empty())
        LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, wide.data(), static_cast<int>(wide.size()), wide.data(),
            static_cast<int>(wide.size()), nullptr, nullptr, 0);
    return wide;
}

// The bytes of a format, with the clipboard open.
std::string bytesOf(UINT format) {
    std::string bytes;
    if (const HANDLE data = GetClipboardData(format)) {
        if (const auto content = static_cast<const char*>(GlobalLock(data))) {
            bytes.assign(content, GlobalSize(data));
            GlobalUnlock(data);
        }
    }
    return bytes;
}

// A BMP file is the clipboard's picture with a header before it.
std::string withFileHeader(const std::string& bitmap) {
    BITMAPINFOHEADER info;
    if (bitmap.size() < sizeof(info))
        return "";
    std::memcpy(&info, bitmap.data(), sizeof(info));
    size_t colors = info.biClrUsed ? info.biClrUsed : info.biBitCount <= 8 ? size_t(1) << info.biBitCount : 0;
    if (info.biSize == sizeof(info) && info.biCompression == BI_BITFIELDS)
        colors += 3;
    BITMAPFILEHEADER header{.bfType = 0x4D42};
    header.bfOffBits = static_cast<DWORD>(sizeof(header) + info.biSize + colors * 4);
    header.bfSize = static_cast<DWORD>(sizeof(header) + bitmap.size());
    std::string file(sizeof(header), '\0');
    std::memcpy(file.data(), &header, sizeof(header));
    return file + bitmap;
}

// Nothing when the program that copied it wants it in no history. With the clipboard open.
bool mayRecord() {
    static const UINT excluded = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    static const UINT ignored = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
    static const UINT included = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    if (IsClipboardFormatAvailable(excluded) || IsClipboardFormatAvailable(ignored))
        return false;
    if (!IsClipboardFormatAvailable(included))
        return true;
    const std::string value = bytesOf(included);
    DWORD number = 0;
    if (value.size() < sizeof(number))
        return false;
    std::memcpy(&number, value.data(), sizeof(number));
    return number != 0;
}

std::string textOfClipboard() {
    std::string text;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto content = static_cast<const wchar_t*>(GlobalLock(data))) {
            const size_t length = wcsnlen(content, GlobalSize(data) / sizeof(wchar_t));
            if (length <= longestText)
                text = toUtf8({content, length});
            GlobalUnlock(data);
        }
    }
    return text;
}

// A picture file as PNG, which is far smaller than BMP. Empty when it is none.
std::string asPng(std::string picture) {
    if (picture.starts_with("\x89PNG") || picture.empty())
        return picture;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> from, to;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> page;
    UINT width = 0, height = 0;
    from.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(picture.data()), static_cast<UINT>(picture.size())));
    if (!from || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromStream(from.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
        uint64_t(width) * height > largestPicture || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &to)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(to.Get(), WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&page, nullptr)) ||
        FAILED(page->Initialize(nullptr)) || FAILED(page->WriteSource(frame.Get(), nullptr)) || FAILED(page->Commit()) ||
        FAILED(encoder->Commit()))
        return {};
    STATSTG size{};
    if (FAILED(to->Stat(&size, STATFLAG_NONAME)) || FAILED(to->Seek({}, STREAM_SEEK_SET, nullptr)))
        return {};
    std::string png(static_cast<size_t>(size.cbSize.QuadPart), '\0');
    ULONG read = 0;
    return SUCCEEDED(to->Read(png.data(), static_cast<ULONG>(png.size()), &read)) && read == png.size() ? png : std::string();
}

// "1920 × 1080", from the beginning of a PNG file.
std::string sizeOfPng(std::string_view png) {
    if (png.size() < 24)
        return {};
    const auto number = [&](size_t at) {
        uint32_t value = 0;
        for (size_t i = at; i < at + 4; ++i)
            value = value << 8 | static_cast<unsigned char>(png[i]);
        return value;
    };
    return std::format("{} \u00D7 {}", number(16), number(20));
}

std::vector<std::string> linesOf(std::string_view text) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        lines.emplace_back(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return lines;
}

// The same files in another order, or with other large letters, are the same.
uint64_t hashOf(const std::string& content, ClipKind kind) {
    if (kind != ClipKind::files)
        return clipHash(content);
    std::vector<std::string> paths = linesOf(toUtf8(smallLetters(content)));
    std::ranges::sort(paths);
    std::string all;
    for (const std::string& path : paths)
        all += path + '\n';
    return clipHash(all);
}

} // namespace

std::string pathsOfDrop(std::string_view drop) {
    DROPFILES header;
    if (drop.size() < sizeof(header))
        return {};
    std::memcpy(&header, drop.data(), sizeof(header));
    if (header.pFiles < sizeof(header) || header.pFiles >= drop.size())
        return {};
    drop.remove_prefix(header.pFiles);
    std::wstring names;
    if (header.fWide) {
        names.resize(drop.size() / sizeof(wchar_t));
        std::memcpy(names.data(), drop.data(), names.size() * sizeof(wchar_t));
    } else if (const int length = MultiByteToWideChar(CP_ACP, 0, drop.data(), static_cast<int>(drop.size()), nullptr, 0); length > 0) {
        names.resize(static_cast<size_t>(length));
        MultiByteToWideChar(CP_ACP, 0, drop.data(), static_cast<int>(drop.size()), names.data(), length);
    }
    // Each ends with a zero, and the list with another.
    std::string paths;
    for (size_t at = 0; at < names.size() && names[at];) {
        const size_t end = std::min(names.find(L'\0', at), names.size());
        const std::wstring name = names.substr(at, end - at);
        if (name.contains(L'\n'))
            return {};
        paths += (paths.empty() ? "" : "\n") + toUtf8(name);
        at = end + 1;
    }
    return paths.size() <= longestText ? paths : "";
}

std::string pictureOfClipboard() {
    std::string bytes = bytesOf(RegisterClipboardFormatW(L"PNG"));
    if (!bytes.starts_with("\x89PNG"))
        return withFileHeader(bytesOf(CF_DIB));
    // Windows can hand out more than the file, which would then be another picture each time.
    if (const size_t end = bytes.rfind("IEND"); end != std::string::npos)
        bytes.resize(std::min(end + 8, bytes.size()));
    return bytes;
}

ClipboardAside::ClipboardAside() : before_(GetClipboardSequenceNumber()) { asideMutex.lock(); }
ClipboardAside::~ClipboardAside() {
    if (const DWORD number = GetClipboardSequenceNumber(); number != before_ && !left_)
        asideNumber = number;
    asideMutex.unlock();
}

namespace {

// Another program can have it open for a moment.
bool openClipboard(ULONGLONG patience) {
    for (const ULONGLONG end = GetTickCount64() + patience; !OpenClipboard(nullptr); Sleep(5)) {
        if (GetTickCount64() >= end)
            return false;
    }
    return true;
}

HGLOBAL memoryOf(const void* content, size_t size) {
    const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    void* const to = memory ? GlobalLock(memory) : nullptr;
    if (!to) {
        GlobalFree(memory);
        return nullptr;
    }
    std::memcpy(to, content, size);
    GlobalUnlock(memory);
    return memory;
}

bool setOnClipboard(UINT format, const void* content, size_t size) {
    const HGLOBAL memory = memoryOf(content, size);
    if (memory && SetClipboardData(format, memory))
        return true;
    GlobalFree(memory);
    return false;
}

// The first tells by being there that watchers leave the content alone; the zero of the second keeps it out of Windows' history.
UINT excludedFormat() {
    static const UINT format = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    return format;
}
UINT includedFormat() {
    static const UINT format = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    return format;
}
// On what Glint lent the clipboard for. Its number alone does not tell: it can also rise when somebody reads.
UINT loanFormat() {
    static const UINT format = RegisterClipboardFormatW(L"Glint Loan");
    return format;
}

constexpr ULONGLONG longestKeeping = 1000; // ms
constexpr size_t mostKept = 256u << 20;    // two pictures of 7680 x 4320 are 253 MB

enum class Worth {
    sign, // counts by being there: who may record it, or that whole lines were copied
    main, // text, files and pictures
    more,
    none // cannot be kept, or Windows makes it from another one
};

Worth worthOf(UINT format) {
    switch (format) {
    case CF_UNICODETEXT:
    case CF_HDROP:
    case CF_DIB:
    case CF_DIBV5:
    case CF_ENHMETAFILE: return Worth::main;
    // Handles. Windows makes each from one of the above, and those from it, so one is always there.
    case CF_BITMAP:
    case CF_PALETTE:
    case CF_METAFILEPICT: return Worth::none;
    default: break;
    }
    // Only their owner knows what they are, and draws or frees them.
    if ((format >= CF_OWNERDISPLAY && format <= CF_DSPENHMETAFILE) || (format >= CF_PRIVATEFIRST && format <= CF_GDIOBJLAST))
        return Worth::none;
    wchar_t text[256] = L"";
    if (format < 0xC000 || !GetClipboardFormatNameW(format, text, 256))
        return Worth::more;
    const auto is = [&](std::initializer_list<const wchar_t*> names) {
        return std::ranges::any_of(names, [&](const wchar_t* name) { return _wcsicmp(text, name) == 0; });
    };
    // The two of Visual Studio, which other editors have too, come without content.
    if (is({L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard",
            L"Clipboard Viewer Ignore", L"MSDEVColumnSelect", L"MSDEVLineSelect"}))
        return Worth::sign;
    if (is({L"HTML Format", L"Rich Text Format", L"PNG"}))
        return Worth::main;
    // The first two lead to the object of the program that copied, which ends with the next copy. Asking Office for the links
    // changes the document, and for the objects it can show a message. What files from a mail or another PC have in them
    // comes piece by piece, and without it their names are of no use.
    if (is({L"DataObject", L"Ole Private Data", L"Link Source", L"Link Source Descriptor", L"ObjectLink", L"OwnerLink", L"Native",
            L"Embed Source", CFSTR_FILECONTENTS, CFSTR_FILEDESCRIPTORW, CFSTR_FILEDESCRIPTORA, L"Glint Loan"}))
        return Worth::none;
    return Worth::more;
}

} // namespace

void ClipboardLoan::Free::operator()(void* memory) const { GlobalFree(memory); }
void ClipboardLoan::FreePicture::operator()(void* picture) const { DeleteEnhMetaFile(static_cast<HENHMETAFILE>(picture)); }

ClipboardLoan::ClipboardLoan() : trial_(GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) != 0) {
    if (trial_) {
        lent_ = true;
        return;
    }
    if (!openClipboard(500))
        return;
    lent_ = keep();
    CloseClipboard();
}

// With the clipboard open.
bool ClipboardLoan::keep() {
    parts_.clear();
    // It would have to be asked for what it has not made yet, and does not answer.
    if (const HWND owner = GetClipboardOwner(); owner && IsHungAppWindow(owner))
        return false;
    struct Wanted {
        UINT format;
        Worth worth;
        size_t place;
    };
    std::vector<Wanted> all;
    for (UINT format = 0; (format = EnumClipboardFormats(format));) {
        if (const Worth worth = worthOf(format); worth != Worth::none)
            all.push_back({format, worth, all.size()});
    }
    std::ranges::stable_sort(all, {}, &Wanted::worth);
    const ULONGLONG end = GetTickCount64() + longestKeeping;
    size_t room = mostKept, lost = 0;
    bool mainKept = false, mainLost = false;
    for (const Wanted& each : all) {
        const bool sign = each.worth == Worth::sign;
        Part part{.format = each.format, .place = each.place};
        size_t size = 0;
        const bool late = !sign && GetTickCount64() > end;
        // Makes the owner produce it, when it has not yet.
        const HANDLE data = late ? nullptr : GetClipboardData(each.format);
        if (data && each.format == CF_ENHMETAFILE) {
            size = GetEnhMetaFileBits(static_cast<HENHMETAFILE>(data), 0, nullptr);
            if (size <= room)
                part.picture.reset(CopyEnhMetaFileW(static_cast<HENHMETAFILE>(data), nullptr));
        } else if (data) {
            size = GlobalSize(data);
            if (const void* const content = size && size <= room ? GlobalLock(data) : nullptr) {
                part.memory.reset(memoryOf(content, size));
                GlobalUnlock(data);
            }
        }
        // It has to be there again, whatever it says.
        if (constexpr DWORD nothing = 0; sign && !part.memory)
            part.memory.reset(memoryOf(&nothing, sizeof(nothing)));
        if (part.memory || part.picture) {
            room -= std::min(size, room);
            mainKept = mainKept || each.worth == Worth::main;
            parts_.push_back(std::move(part));
        } else if (late || size) {
            ++lost;
            mainLost = mainLost || each.worth == Worth::main;
        }
    }
    std::ranges::sort(parts_, {}, &Part::place);
    before_ = GetClipboardSequenceNumber();
    if (mainLost && !mainKept) {
        log::write(log::Level::warning, "clipboard", "What was copied is too large, or takes too long, to be put back later, so it was left there");
        parts_.clear();
        return false;
    }
    if (lost)
        log::write(log::Level::info, "clipboard", std::format("{} of the forms of what was copied were too large or took too long to keep", lost));
    return true;
}

bool ClipboardLoan::put(std::string_view text) {
    if (trial_)
        return true;
    if (!lent_ || !openClipboard(500))
        return false;
    // Somebody copied since. Then that is what comes back.
    if (GetClipboardSequenceNumber() != before_ && !(lent_ = keep())) {
        CloseClipboard();
        return false;
    }
    const std::wstring wide = toWide(text);
    constexpr DWORD no = 0;
    EmptyClipboard();
    const bool copied = setOnClipboard(CF_UNICODETEXT, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
    for (const UINT format : {excludedFormat(), includedFormat(), loanFormat()})
        setOnClipboard(format, &no, sizeof(no));
    ours_ = GetClipboardSequenceNumber();
    CloseClipboard();
    return copied;
}

bool ClipboardLoan::taken() {
    const DWORD number = GetClipboardSequenceNumber();
    if (trial_ || number == before_)
        return false;
    ours_ = number;
    return true;
}

bool ClipboardLoan::read(const std::function<void()>& work) {
    if (trial_ || !openClipboard(50))
        return false;
    work();
    ours_ = GetClipboardSequenceNumber();
    CloseClipboard();
    return true;
}

// With the clipboard open.
void ClipboardLoan::putBack() {
    EmptyClipboard();
    size_t lost = 0;
    for (Part& part : parts_) {
        if (!SetClipboardData(part.format, part.memory ? part.memory.get() : part.picture.get())) {
            ++lost;
            continue;
        }
        // It is Windows' now.
        (void)part.memory.release();
        (void)part.picture.release();
    }
    // The histories have it since it was copied.
    constexpr DWORD no = 0;
    for (const UINT format : {excludedFormat(), includedFormat()}) {
        if (!parts_.empty() && !IsClipboardFormatAvailable(format))
            setOnClipboard(format, &no, sizeof(no));
    }
    if (lost)
        log::write(log::Level::warning, "clipboard", std::format("{} of {} forms of what was copied could not be put back", lost, parts_.size()));
}

ClipboardLoan::~ClipboardLoan() {
    if (trial_ || !lent_) {
        aside_.leave();
        return;
    }
    if (GetClipboardSequenceNumber() == before_)
        return;
    // The program that it was pasted into can still be reading.
    if (!openClipboard(3000)) {
        log::write(log::Level::warning, "clipboard", "Another program does not let go of the clipboard, so what was copied could not be put back");
        return;
    }
    if (ours_ && (GetClipboardSequenceNumber() == ours_ || IsClipboardFormatAvailable(loanFormat())))
        putBack();
    else
        aside_.leave();
    CloseClipboard();
}

bool isProtected(const std::filesystem::path& file) { return file.extension() == clipEnding; }

std::optional<std::string> readProtected(const std::filesystem::path& file) {
    const auto content = isProtected(file) || file.filename() == indexFile ? readFile(file) : std::nullopt;
    return content ? converted(*content, false) : std::nullopt;
}

std::filesystem::path ClipboardHistory::fileOf(const Clip& clip) const {
    return folder_ / (std::to_wstring(clip.id) + clipEnding);
}

void ClipboardHistory::removeFiles(const std::vector<Clip>& clips) const {
    std::error_code ignored;
    for (const Clip& clip : clips) {
        if (clip.apart)
            std::filesystem::remove(fileOf(clip), ignored);
    }
}

// False when it is there and cannot be read now; then nothing writes over it.
bool ClipboardHistory::load() {
    if (clips_)
        return true;
    const std::filesystem::path file = folder_ / indexFile;
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        if (error)
            return false;
        clips_.emplace();
        return true;
    }
    const auto content = readFile(file);
    if (!content)
        return false;
    const auto plain = converted(*content, false);
    // What is not from Windows at all gives the second one. Others can mean that the key is not there now.
    if (const DWORD error = plain ? 0 : GetLastError(); error && error != ERROR_INVALID_DATA && error != ERROR_INVALID_PARAMETER)
        return false;
    clips_ = plain ? readClips(*plain) : std::nullopt;
    if (clips_)
        return true;
    // Damaged. Kept, as the other files of the launcher are, with what belongs to it.
    std::filesystem::path aside = folder_;
    aside += L".damaged";
    std::filesystem::remove_all(aside, error);
    std::filesystem::rename(folder_, aside, error);
    if (error)
        return false;
    clips_.emplace();
    return true;
}

bool ClipboardHistory::save() {
    const bool saved = writeProtected(folder_ / indexFile, writeClips(*clips_));
    // What is in the file counts.
    if (!saved || !looking_)
        drop();
    return saved;
}

void ClipboardHistory::drop() {
    clips_.reset();
    searched_.clear();
}

std::optional<std::vector<ClipboardHistory::Entry>> ClipboardHistory::find(
    std::string_view text, size_t count, std::optional<ClipKind> kind) {
    looking_ = true;
    const std::lock_guard lock(mutex_);
    if (!load())
        return std::nullopt;
    const std::wstring wanted = smallLetters(text);
    std::vector<Entry> found;
    for (const Clip& clip : clips_->all) {
        if (kind && clip.kind != *kind)
            continue;
        const auto [searched, isNew] = searched_.try_emplace(clip.id);
        Searched& its = searched->second;
        if (isNew) {
            its.text = clip.kind != ClipKind::picture && clip.apart ? readProtected(fileOf(clip)).value_or("") : clip.text;
            its.lowered = smallLetters(clip.kind == ClipKind::picture ? "picture " + clip.text : its.text);
        }
        if ((!clip.pinned && !count) || !its.lowered.contains(wanted))
            continue;
        if (!clip.pinned)
            --count;
        found.push_back({.id = clip.id, .text = its.text, .picture = clip.kind == ClipKind::picture ? toUtf8(fileOf(clip).wstring()) : "",
            .files = clip.kind == ClipKind::files ? linesOf(its.text) : std::vector<std::string>(), .pinned = clip.pinned, .time = clip.time});
    }
    if (!looking_)
        drop();
    return found;
}

bool ClipboardHistory::add(std::string content, ClipKind kind, int64_t time) {
    const std::lock_guard lock(mutex_);
    if (content.empty() || !load())
        return false;
    const bool picture = kind == ClipKind::picture;
    Clip clip{.kind = kind, .apart = picture || content.size() > shortText, .time = time, .bytes = content.size(),
        .hash = hashOf(content, kind)};
    clip.text = picture ? sizeOfPng(content) : clip.apart ? "" : content;
    const Clips::Added added = clips_->add(std::move(clip), {.count = count_, .bytes = bytes_});
    const Clip first = added.id ? clips_->all.front() : Clip();
    // Its file first, so the index never names one that is not there.
    if (!added.id || (first.apart && !added.known && !writeProtected(fileOf(first), content))) {
        drop();
        return false;
    }
    if (!save()) {
        if (!added.known)
            removeFiles({first});
        return false;
    }
    removeFiles(added.dropped);
    return true;
}

ClipboardHistory::Copied ClipboardHistory::copy(uint64_t id) {
    std::string content;
    ClipKind kind = ClipKind::text;
    {
        const std::lock_guard lock(mutex_);
        if (!load())
            return Copied::no;
        const auto clip = std::ranges::find(clips_->all, id, &Clip::id);
        if (clip != clips_->all.end()) {
            kind = clip->kind;
            content = clip->apart ? readProtected(fileOf(*clip)).value_or("") : clip->text;
        }
        if (!looking_)
            drop();
    }
    if (content.empty())
        return Copied::no;
    bool copied = false;
    if (kind == ClipKind::files) {
        std::vector<std::string> paths = linesOf(content);
        if (const std::vector<std::string> missing = missingFiles(paths); missing.size() == paths.size()) {
            return Copied::missing;
        } else if (!missing.empty()) {
            std::erase_if(paths, [&](const std::string& path) { return std::ranges::contains(missing, path); });
            // The entry stays as it was copied, and those that are left do not become another one.
            const ClipboardAside aside;
            copied = copyFiles(paths);
        } else {
            copied = copyFiles(paths);
        }
    } else {
        copied = kind == ClipKind::picture ? copyPictureContent(content) : copyText(content);
    }
    return copied ? Copied::yes : Copied::no;
}

bool ClipboardHistory::pin(uint64_t id, bool pinned) {
    const std::lock_guard lock(mutex_);
    return load() && clips_->pin(id, pinned) && save();
}

bool ClipboardHistory::remove(uint64_t id) {
    const std::lock_guard lock(mutex_);
    if (!load())
        return false;
    const auto removed = clips_->remove(id);
    if (!removed || !save())
        return false;
    searched_.erase(id);
    removeFiles({*removed});
    return true;
}

bool ClipboardHistory::clear() {
    const std::lock_guard lock(mutex_);
    std::error_code error;
    if (!load())
        return std::filesystem::remove_all(folder_, error) && !error;
    const std::vector<Clip> removed = clips_->clear();
    if (!save())
        return false;
    for (const Clip& clip : removed)
        searched_.erase(clip.id);
    removeFiles(removed);
    std::filesystem::path aside = folder_;
    aside += L".damaged";
    std::filesystem::remove_all(aside, error);
    return true;
}

void ClipboardHistory::limit(ClipLimits limits) {
    count_ = limits.count;
    bytes_ = limits.bytes;
}

void ClipboardHistory::forget() {
    looking_ = false;
    // Whoever has it now sees to that when they are done.
    if (const std::unique_lock lock(mutex_, std::try_to_lock); lock)
        drop();
}

bool recordClipboard(ClipboardHistory& history, void* stop) {
    std::string content;
    ClipKind kind = ClipKind::text;
    {
        const std::lock_guard lock(asideMutex);
        if (asideNumber && GetClipboardSequenceNumber() == asideNumber)
            return false;
        bool open = false;
        for (DWORD wait = 5; !(open = OpenClipboard(nullptr)) && wait <= 320; wait *= 2) {
            if (!stop)
                Sleep(wait);
            else if (WaitForSingleObject(stop, wait) == WAIT_OBJECT_0)
                return false;
        }
        if (!open)
            return false;
        if (mayRecord()) {
            // Copied files can come with their names as a text, or with what is in them as a picture.
            content = pathsOfDrop(bytesOf(CF_HDROP));
            if (!content.empty()) {
                kind = ClipKind::files;
            } else {
                // Cells of a table are a picture too, but above all a text.
                kind = IsClipboardFormatAvailable(CF_UNICODETEXT) ? ClipKind::text : ClipKind::picture;
                content = kind == ClipKind::picture ? pictureOfClipboard() : textOfClipboard();
            }
        }
        CloseClipboard();
    }
    if (kind == ClipKind::picture) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        content = asPng(std::move(content));
        if (SUCCEEDED(com))
            CoUninitialize();
    }
    using namespace std::chrono;
    return history.add(
        std::move(content), kind, duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
}

ClipboardRecorder::ClipboardRecorder(std::shared_ptr<ClipboardHistory> history)
    : stop_(CreateEventW(nullptr, TRUE, FALSE, nullptr), [](void* event) { CloseHandle(event); }),
      // The thread has a share in both, because it can be left behind.
      thread_([stop = stop_, history = std::move(history)] {
          const HWND window = CreateWindowExW(
              0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
          if (!window)
              return;
          const auto copied = [] {
              bool any = false;
              MSG message;
              while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                  any = any || message.message == WM_CLIPBOARDUPDATE;
                  DispatchMessageW(&message);
              }
              return any;
          };
          const HANDLE wake = stop.get();
          if (AddClipboardFormatListener(window)) {
              while (MsgWaitForMultipleObjectsEx(1, &wake, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) != WAIT_OBJECT_0) {
                  if (!copied())
                      continue;
                  // Many programs open it several times for one copy: it is left to them, and read once.
                  if (WaitForSingleObject(wake, 30) == WAIT_OBJECT_0)
                      break;
                  copied();
                  recordClipboard(*history, wake);
              }
              RemoveClipboardFormatListener(window);
          }
          DestroyWindow(window);
      }) {}

ClipboardRecorder::~ClipboardRecorder() {
    SetEvent(stop_.get());
    // It can be in the middle of a large picture, or wait for a program that does not hand out what it copied.
    if (WaitForSingleObject(thread_.native_handle(), 300) == WAIT_OBJECT_0)
        thread_.join();
    else
        thread_.detach();
}

} // namespace launcher
