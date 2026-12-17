#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include "shot.h"

using namespace Gdiplus;
static ULONG_PTR g_tok;

static bool encoder(const WCHAR *mime, CLSID *out) {
    UINT n = 0, sz = 0;
    GetImageEncodersSize(&n, &sz);
    if (!sz) return false;
    ImageCodecInfo *ci = (ImageCodecInfo *)malloc(sz);
    GetImageEncoders(n, sz, ci);
    bool ok = false;
    for (UINT i = 0; i < n; i++)
        if (!wcscmp(ci[i].MimeType, mime)) { *out = ci[i].Clsid; ok = true; break; }
    free(ci);
    return ok;
}

extern "C" BOOL shot_init(void) {
    GdiplusStartupInput in;
    return GdiplusStartup(&g_tok, &in, NULL) == Ok;
}
extern "C" void shot_shutdown(void) { if (g_tok) GdiplusShutdown(g_tok); g_tok = 0; }

extern "C" BOOL shot_capture_rect_jpeg(const wchar_t *path, int vx, int vy, int vw, int vh) {
    if (vw <= 0 || vh <= 0) return FALSE;
    HDC sd = GetDC(NULL), md = CreateCompatibleDC(sd);
    HBITMAP bm = CreateCompatibleBitmap(sd, vw, vh);
    HGDIOBJ old = SelectObject(md, bm);
    BOOL ok = BitBlt(md, 0, 0, vw, vh, sd, vx, vy, SRCCOPY);
    SelectObject(md, old);
    DeleteDC(md); ReleaseDC(NULL, sd);
    BOOL res = FALSE;
    if (ok) {
        CLSID jpg;
        Bitmap *b = Bitmap::FromHBITMAP(bm, NULL);
        if (b && encoder(L"image/jpeg", &jpg)) {
            EncoderParameters ep;
            ULONG q = 60;
            ep.Count = 1;
            ep.Parameter[0].Guid = EncoderQuality;
            ep.Parameter[0].Type = EncoderParameterValueTypeLong;
            ep.Parameter[0].NumberOfValues = 1;
            ep.Parameter[0].Value = &q;
            res = (b->Save(path, &jpg, &ep) == Ok);
        }
        delete b;
    }
    DeleteObject(bm);
    return res;
}

extern "C" BOOL shot_capture_jpeg(const wchar_t *path) {
    return shot_capture_rect_jpeg(path, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
}

extern "C" HBITMAP shot_load_thumb(const wchar_t *path, int maxw, int maxh, int *outw, int *outh) {
    Bitmap src(path);
    if (src.GetLastStatus() != Ok) return NULL;
    int w = (int)src.GetWidth(), h = (int)src.GetHeight();
    if (w <= 0 || h <= 0) return NULL;
    double s = 1.0;
    if (w > maxw) s = (double)maxw / w;
    if (h * s > maxh) s = (double)maxh / h;
    int tw = (int)(w * s), th = (int)(h * s);
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    Bitmap dst(tw, th, PixelFormat24bppRGB);
    Graphics g(&dst);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.DrawImage(&src, 0, 0, tw, th);
    HBITMAP hb = NULL;
    dst.GetHBITMAP(Color(0, 0, 0), &hb);
    if (outw) *outw = tw;
    if (outh) *outh = th;
    return hb;
}
