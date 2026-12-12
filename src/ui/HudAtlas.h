#pragma once
#include "../render/DxContext.h"
#include "../render/TextureUtil.h"

namespace ww {
// Rasterize only once, at load. The HUD shader can then composite moving
// readouts at display resolution without transferring whole UI frames.
inline Microsoft::WRL::ComPtr<ID3D12Resource> BuildHudAtlas(const DxContext& context) {
    constexpr int size = 1024, height=2048;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=size;
    bi.bmiHeader.biHeight=-height;
    bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32;
    void* data=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);
    auto bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,nullptr,0);
    if(!dc || !bmp) {
        if(dc) DeleteDC(dc);
        if(bmp) DeleteObject(bmp);
        throw std::runtime_error("Cannot allocate flight display");
    }
    const auto priorBitmap=SelectObject(dc,bmp);
    PatBlt(dc,0,0,size,height,BLACKNESS);
    SetTextColor(dc,RGB(255,255,255));
    SetBkMode(dc,TRANSPARENT);
    const auto font=[](int h,const wchar_t* family) {
        return CreateFontW(-h,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,family);
    };
    const auto digits=font(82,L"Arial");
    const auto labels=font(39,L"Microsoft YaHei UI");
    const auto old=SelectObject(dc,digits);
    constexpr wchar_t series[]=L"0123456789:./";
    for(int i=0;i<13;i++){
        RECT r{i*64,0,i*64+64,96};
        DrawTextW(dc,series+i,1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    }
    SelectObject(dc,labels);
    // Use the spare area next to the digits for transient camera notices.
    RECT good{840,0,1024,60}, bad{840,64,1024,124};
    DrawTextW(dc,L"截图已存",-1,&good,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    DrawTextW(dc,L"保存失败",-1,&bad,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    constexpr const wchar_t* strings[]={
        L"KM/H",L"BOOST",L"高度",L"M",L"环港计时赛",L"自由飞行",L"方向键  环绕    滚轮  缩放",L"右摇杆  环绕    扳机  缩放",
        L"精准穿门",L"穿门成功",L"错过光门  ·  R 复位",L"错过光门  ·  X 复位",L"出发",L"F12  拍摄    H  隐藏    F  返回",
        L"油门",L"刹车",L"换街区",L"增压",
        L"航向",L"高度",L"西岸长航线",L"X  拍摄    Y  隐藏    B  返回",L"NIGHTLINE",L"能量恢复中",
        L"领先纪录",L"落后纪录",L"与纪录持平",L"秒",
        L"鱼市夜街",L"环港商业街",L"西岸食集",L"东港车站",L"云顶天际线",L"中央运河",
        L"操控指南",L"暂停",
        L"通行净高",L"地面",L"起点",L"门",
        L"雾港",L"上升",L"下降",L"视角",L"霓虹夜祭",L"北辰灯市"
    };
    for(int i=0;i<int(std::size(strings));i++){
        RECT r{i%2*512,128+i/2*64,i%2*512+512,192+i/2*64};
        DrawTextW(dc,strings[i],-1,&r,DT_SINGLELINE|DT_LEFT|DT_VCENTER|DT_NOPREFIX);
    }
    // Fixed-width input glyphs. The shader adds keycap and trigger contours
    // so the labels can share one antialiased, mipmapped atlas.
    constexpr const wchar_t* controls[]={L"W",L"S",L"F2",L"Shift",L"RT",L"LT",L"LB",L"RB",
                                         L"Esc",L"V",L"Y",L"A",L"X",L"R",L"Tab",L"F"};
    const auto controlsFont=font(43,L"Arial");
    SelectObject(dc,controlsFont);
    for(int i=0;i<static_cast<int>(std::size(controls));++i) {
        RECT r{(i%8)*128,1600+(i/8)*80,(i%8+1)*128,1680+(i/8)*80};
        DrawTextW(dc,controls[i],-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    }
    // Individual upright types for suspended noren panels, arranged in
    // the unused 960 x 288 portion of the instrumentation texture.
    const auto festivalFont=font(78,L"Yu Gothic");
    SelectObject(dc,festivalFont);
    constexpr wchar_t types[]=L"夏まつり錦鯉祭宵宮星夜市通桜吹雪和太鼓花火雲見月踊楽浮世絵風";
    static_assert(std::size(types)==31);
    for(int i=0;i<30;i++) {
        RECT r{i%10*96,1760+i/10*96,i%10*96+96,1856+i/10*96};
        DrawTextW(dc,types+i,1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
    }
    GdiFlush();
    SelectObject(dc,labels);
    DeleteObject(festivalFont);
    SelectObject(dc,labels);
    DeleteObject(controlsFont);
    SelectObject(dc,old);
    SelectObject(dc,priorBitmap);
    DeleteObject(digits);
    DeleteObject(labels);
    DeleteDC(dc);
    const auto chain=BuildMipChainRGBA8(static_cast<const uint8_t*>(data),size,height,false,false);
    DeleteObject(bmp);
    return context.UploadTexture2DMips(size,height,DXGI_FORMAT_R8G8B8A8_UNORM,chain,SRV_FlightAtlas,L"Nightline instrumentation");
}
}
