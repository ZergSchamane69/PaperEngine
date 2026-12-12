#include "thumbnails.hpp"
#include "control/store.hpp"
#include <wincodec.h>
#include <algorithm>

namespace paper::manager {
namespace {
template<typename T> void dropBitmap(T handle) { if (handle) DeleteObject(handle); }
using Bitmap = std::unique_ptr<std::remove_pointer_t<HBITMAP>,decltype(&dropBitmap<HBITMAP>)>;
Bitmap createBitmap(int width,int height,void** pixels) {
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB,0,0,0,0,0};
    return Bitmap(CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,pixels,nullptr,0),dropBitmap<HBITMAP>);
}
winrt::com_ptr<IWICImagingFactory> factory() {
    winrt::com_ptr<IWICImagingFactory> result;
    hrCheck(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(result.put())),"WIC");
    return result;
}
struct Dc {
    HDC handle = CreateCompatibleDC(nullptr);
    ~Dc() { if (handle) DeleteDC(handle); }
};
void trim(const std::filesystem::path& root) {
    struct Entry { std::filesystem::path file; std::filesystem::file_time_type time; uintmax_t bytes; };
    std::vector<Entry> entries;
    uintmax_t bytes{};
    std::error_code error;
    for (std::filesystem::directory_iterator it(root,error),end; !error && it!=end; it.increment(error)) {
        if (it->path().extension()!=L".png" || !control::isPlainFile(it->path())) continue;
        const auto fileSize = it->file_size(error);
        if (error) break;
        const auto time = it->last_write_time(error);
        if (error) break;
        bytes += fileSize;
        entries.push_back({it->path(),time,fileSize});
    }
    std::ranges::sort(entries,{},&Entry::time);
    for (const auto& entry : entries) {
        if (bytes<=64*1024*1024) break;
        if (std::filesystem::remove(entry.file,error)) bytes -= entry.bytes;
    }
}
}
std::filesystem::path thumbnailFile(std::wstring_view id,std::wstring_view style,UINT dpi) {
    uint64_t hash = 14695981039346656037ull;
    for (const auto ch : style) hash = (hash^uint64_t(ch))*1099511628211ull;
    auto directory = control::storeRoot()/L"Cache"/L"thumbnails";
    return directory/(std::wstring(id)+L"-r1-"+std::to_wstring(dpi)+L"-"+std::to_wstring(hash)+L".png");
}
HBITMAP captureThumbnail(HWND window,int width,int height) {
    RECT area{};
    if (!GetClientRect(window,&area) || area.right<=0 || area.bottom<=0) return nullptr;
    void* pixels{};
    Dc source, target;
    auto original = createBitmap(area.right,area.bottom,&pixels);
    if (!original || !source.handle || !target.handle) return nullptr;
    auto scaled = createBitmap(width,height,&pixels);
    if (!scaled) return nullptr;
    const auto previous = SelectObject(source.handle,original.get());
    const auto targetPrevious = SelectObject(target.handle,scaled.get());
    const bool captured = PrintWindow(window,source.handle,PW_CLIENTONLY | 2)!=FALSE;
    SetStretchBltMode(target.handle,HALFTONE);
    const bool resized = captured && StretchBlt(target.handle,0,0,width,height,source.handle,0,0,
        area.right,area.bottom,SRCCOPY);
    SelectObject(target.handle,targetPrevious);
    SelectObject(source.handle,previous);
    if (!resized) return nullptr;
    GdiFlush();
    const auto rgba = std::span(static_cast<const uint32_t*>(pixels),size_t(width)*height);
    if (std::ranges::all_of(rgba,[&](uint32_t color) { return (color&0xffffff)==(rgba.front()&0xffffff); }))
        return nullptr;
    return scaled.release();
}
HBITMAP readThumbnail(const std::filesystem::path& file,int width,int height) try {
    if (!control::isPlainFile(file)) return nullptr;
    const auto imaging = factory();
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    hrCheck(imaging->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.put()),"thumbnail decoder");
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    hrCheck(decoder->GetFrame(0,frame.put()),"thumbnail frame");
    UINT w{}, h{};
    hrCheck(frame->GetSize(&w,&h),"thumbnail size");
    if (w!=UINT(width) || h!=UINT(height)) return nullptr;
    winrt::com_ptr<IWICFormatConverter> converter;
    hrCheck(imaging->CreateFormatConverter(converter.put()),"thumbnail pixel converter");
    hrCheck(converter->Initialize(frame.get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,
        WICBitmapPaletteTypeCustom),"thumbnail pixel format");
    void* pixels{};
    auto bitmap = createBitmap(width,height,&pixels);
    if (!bitmap) return nullptr;
    hrCheck(converter->CopyPixels(nullptr,w*4,w*h*4,static_cast<BYTE*>(pixels)),"thumbnail pixels");
    return bitmap.release();
} catch (...) { return nullptr; }
void saveThumbnail(const std::filesystem::path& file,HBITMAP bitmap) {
    if (!bitmap || control::isPlainFile(file)) return;
    std::filesystem::create_directories(file.parent_path());
    const auto temporary = file.parent_path()/(control::uuid()+L".tmp");
    struct Temp {
        std::filesystem::path file;
        ~Temp() { DeleteFileW(file.c_str()); }
    } cleanup{temporary};
    const auto imaging = factory();
    {
        winrt::com_ptr<IWICStream> stream;
        hrCheck(imaging->CreateStream(stream.put()),"thumbnail stream");
        hrCheck(stream->InitializeFromFilename(temporary.c_str(),GENERIC_WRITE),"thumbnail destination");
        winrt::com_ptr<IWICBitmapEncoder> encoder;
        hrCheck(imaging->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.put()),"PNG encoder");
        hrCheck(encoder->Initialize(stream.get(),WICBitmapEncoderNoCache),"thumbnail encoder init");
        winrt::com_ptr<IWICBitmapFrameEncode> frame;
        hrCheck(encoder->CreateNewFrame(frame.put(),nullptr),"thumbnail output frame");
        hrCheck(frame->Initialize(nullptr),"thumbnail output init");
        winrt::com_ptr<IWICBitmap> source;
        hrCheck(imaging->CreateBitmapFromHBITMAP(bitmap,nullptr,WICBitmapIgnoreAlpha,source.put()),"thumbnail source");
        hrCheck(frame->WriteSource(source.get(),nullptr),"write thumbnail");
        hrCheck(frame->Commit(),"commit thumbnail frame");
        hrCheck(encoder->Commit(),"commit thumbnail PNG");
    }
    MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH);
    trim(file.parent_path());
}
}
