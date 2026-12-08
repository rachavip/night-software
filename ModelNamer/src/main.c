/* -*- coding: utf-8 -*-
 * 模型改名工具 C 版：纯 Win32 API + GDI+ 动画背景 + cJSON 读写
 * 功能与 Python 版对齐：地址切换记忆、.bak 备份、写回校验、五版式（编译期宏选择）
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>     /* ShellExecuteW：点 GitHub 标志开浏览器 */
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#ifdef MFPLAY_VER
#include <mfapi.h>        /* MFStartup / MF 版本号 */
#include <mfidl.h>        /* IMFMediaSink 等前置声明 */
#include <mfreadwrite.h>  /* IMFSourceReader：把 mp4 逐帧解出来 */
#ifndef VIDEO_W
#define VIDEO_W 1470
#define VIDEO_H  630
#endif
#endif

/* ---------------- 编译期版式选择 ----------------
 * -DLAYOUT=0 纯白底（0.0 最初版 / 0.1 纯白底）
 * -DLAYOUT=1 全窗口铺满（0.2）
 * -DLAYOUT=2 背景铺满 + 半透明面板（0.3）
 * -DLAYOUT=3 顶部横幅 + 白底（0.4）
 * -DLAYOUT=4 背景铺满 + 白卡（0.5）
 * -DTAG_ORIGIN=1 时 LAYOUT=0 显示「0.0 最初版」
 */
#ifndef LAYOUT
#define LAYOUT 1
#endif
#define LAY_WHITE  0
#define LAY_FULL   1
#define LAY_GLASS  2
#define LAY_BANNER 3
#define LAY_CARD   4
#define BANNER_H   92

#if defined(MFPLAY_VER)
#define LAYOUT_TAG L"0.3 排版修正"
#elif LAYOUT == LAY_WHITE
#if defined(TAG_ORIGIN)
#define LAYOUT_TAG L"0.0 最初版"
#else
#define LAYOUT_TAG L"0.1 纯白底"
#endif
#elif LAYOUT == LAY_FULL
#define LAYOUT_TAG L"0.2 全窗口背景"
#elif LAYOUT == LAY_GLASS
#define LAYOUT_TAG L"0.3 背景+半透明"
#elif LAYOUT == LAY_BANNER
#define LAYOUT_TAG L"0.4 顶部横幅"
#else
#define LAYOUT_TAG L"0.5 背景+白卡"
#endif

/* ---------------- GDI+ flat API（gdiplus.dll，C 直接声明）---------------- */
typedef int GpStatus;
typedef struct GpGraphics GpGraphics;
typedef struct GpImage    GpImage;
typedef struct GpBrush    GpBrush;
typedef struct GpSolidFill GpSolidFill;
typedef struct GpPen      GpPen;
typedef unsigned long     ARGB;
typedef float             REAL;
typedef int               GpUnit;   /* UnitPixel = 2 */

typedef struct {
    UINT32 GdiplusVersion;
    void  *DebugEventCallback;
    BOOL   SuppressBackgroundThread;
    BOOL   SuppressExternalCodecs;
} GdiplusStartupInput;

__declspec(dllimport) GpStatus WINAPI GdiplusStartup(ULONG_PTR *token,
        const GdiplusStartupInput *input, void *output);
__declspec(dllimport) GpStatus WINAPI GdipCreateBitmapFromStream(IStream *stream,
        GpImage **image);
__declspec(dllimport) GpStatus WINAPI GdipCreateBitmapFromHBITMAP(HBITMAP hbm,
        HPALETTE pal, GpImage **image);
__declspec(dllimport) GpStatus WINAPI GdipDisposeImage(GpImage *image);
__declspec(dllimport) GpStatus WINAPI GdipGetImageWidth(GpImage *image, UINT *w);
__declspec(dllimport) GpStatus WINAPI GdipGetImageHeight(GpImage *image, UINT *h);
__declspec(dllimport) GpStatus WINAPI GdipCreateFromHDC(HDC hdc, GpGraphics **g);
__declspec(dllimport) GpStatus WINAPI GdipDeleteGraphics(GpGraphics *g);
__declspec(dllimport) GpStatus WINAPI GdipGraphicsClear(GpGraphics *g, ARGB c);
__declspec(dllimport) GpStatus WINAPI GdipSetInterpolationMode(GpGraphics *g, int m);
__declspec(dllimport) GpStatus WINAPI GdipSetPixelOffsetMode(GpGraphics *g, int m);
__declspec(dllimport) GpStatus WINAPI GdipDrawImageRectRectI(GpGraphics *g, GpImage *img,
        INT dx, INT dy, INT dw, INT dh,
        INT sx, INT sy, INT sw, INT sh,
        GpUnit unit, void *attr, void *abort1, void *abort2);
__declspec(dllimport) GpStatus WINAPI GdipCreateSolidFill(ARGB color, GpSolidFill **b);
__declspec(dllimport) GpStatus WINAPI GdipFillRectangleI(GpGraphics *g, GpBrush *b,
        INT x, INT y, INT w, INT h);
__declspec(dllimport) GpStatus WINAPI GdipDeleteBrush(GpBrush *b);
__declspec(dllimport) GpStatus WINAPI GdipCreatePen1(ARGB color, REAL width,
        GpUnit unit, GpPen **pen);
__declspec(dllimport) GpStatus WINAPI GdipDrawRectangleI(GpGraphics *g, GpPen *p,
        INT x, INT y, INT w, INT h);
__declspec(dllimport) GpStatus WINAPI GdipDrawLineI(GpGraphics *g, GpPen *p,
        INT x1, INT y1, INT x2, INT y2);
__declspec(dllimport) GpStatus WINAPI GdipDeletePen(GpPen *p);
__declspec(dllimport) GpStatus WINAPI GdipSetClipRectI(GpGraphics *g,
        INT x, INT y, INT w, INT h, int combine);
__declspec(dllimport) GpStatus WINAPI GdipResetClip(GpGraphics *g);

/* ---------------- 常量 ---------------- */
#define APP_NAME        L"模型改名工具"
#define WND_CLASS       L"ModelNameEditor"
/* 窗口标题：原名 + 简短版本号（v0.3版），不再带排版说明文字 */
#ifndef VER_TAG
#define VER_TAG LAYOUT_TAG       /* 兜底：实验构建仍显示原标签 */
#endif
#define WND_TITLE       L"模型显示名编辑器 " VER_TAG L"版　　( WorkBuddy专用 )"
#define RES_VIDEO       1000          /* 整段 mp4 RCDATA 资源 */
#define FRAME_RES_BASE  1001          /* 帧 RCDATA 资源 ID 起点 */
#define ICO_APP         1             /* 带字大图标 */
#define ICO_WIN         2             /* 干净小图标 */
#define ID_SAVE         1001
#define ID_RELOAD       1002
#define ID_BROWSE       1003
#define ID_SWITCH       1004
#define ID_ADDR         1005
#define ID_EDIT0        2000
#define TIMER_ANIM      9001
#define MAX_MODELS      128
#define WM_CTLCOLORBTN_X  0x0135
#define WM_CTLCOLORSTATIC 0x0138

/* ---------------- 全局 ---------------- */
static HINSTANCE g_hinst;
static HWND g_main, g_addr, g_status;
static HWND g_listhost;               /* 模型区容器：滚动时卡片裁在列表范围内，不会盖住顶部 */

/* ---------------- GitHub 入口（窗口右下角标志，点击直达仓库） ---------------- */
static void vlog(const char *what, HRESULT hr);   /* 前置声明：实现在视频解码段 */
#ifndef MFPLAY_VER
static void vlog(const char *what, HRESULT hr) { (void)what; (void)hr; }  /* 帧动画版无日志 */
#endif
#define GH_RES  1100                  /* 嵌入的 GitHub 标志 PNG（RCDATA） */
#define GH_URL  L"https://github.com/rachavip/night-software/tree/main/ModelNamer"
static GpImage *g_gh_img;
static RECT g_gh_rect;                /* 客户区内的可点击区域，绘制时更新 */

static void load_gh_icon(void)
{
    HRSRC hr = FindResourceW(g_hinst, MAKEINTRESOURCEW(GH_RES), RT_RCDATA);
    HGLOBAL hres, mem;
    void *data, *locked;
    DWORD size;
    IStream *stream;

    if (!hr) { vlog("gh find", E_FAIL); return; }
    hres = LoadResource(g_hinst, hr);
    data = LockResource(hres);
    size = SizeofResource(g_hinst, hr);
    if (!hres || !data || !size) { vlog("gh resource", E_FAIL); return; }
    mem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!mem) { vlog("gh alloc", E_FAIL); return; }
    locked = GlobalLock(mem);
    if (!locked) { vlog("gh lock", E_FAIL); GlobalFree(mem); return; }
    memcpy(locked, data, size);
    GlobalUnlock(mem);
    if (S_OK == CreateStreamOnHGlobal(mem, TRUE, &stream)) {
        GpStatus st = GdipCreateBitmapFromStream(stream, &g_gh_img);
        vlog("gh decode", (HRESULT)st);
        if (st != 0 || !g_gh_img)
            g_gh_img = NULL;          /* 解码失败就当没有，不影响主功能 */
    } else {
        vlog("gh stream", E_FAIL);
        GlobalFree(mem);
    }
}

/* 右上角画 GitHub 章鱼猫标志（150x150，透明底不挡下层文字） */
static void paint_gh(HDC mem, int cw, int ch)
{
    GpGraphics *g = NULL;

    if (!g_gh_img) return;
    (void)ch;
    g_gh_rect.left = cw - 132;  g_gh_rect.top = 0;    /* 缩小版贴右上角：图无留白，耳朵顶上沿胡子顶右边 */
    g_gh_rect.right = g_gh_rect.left + 132;
    g_gh_rect.bottom = g_gh_rect.top + 113;
    if (GdipCreateFromHDC(mem, &g) == 0 && g) {
        GdipSetInterpolationMode(g, 5);   /* 高质量双线性，缩小不发糊 */
        GdipDrawImageRectRectI(g, g_gh_img,
                               g_gh_rect.left, g_gh_rect.top, 132, 113,
                               0, 0, 264, 226, 2, NULL, NULL, NULL);
        GdipDeleteGraphics(g);
    }
}
static HWND g_sb;                     /* 模型区右侧的滑块（只滚模型，顶部不动） */
static HWND g_child[512]; static int g_nchild;
static HWND g_edit[MAX_MODELS]; static int g_nmodels;
static HFONT g_font, g_font_small, g_font_bold;
static wchar_t g_path[1024];
static BOOL g_status_err;
static cJSON *g_root;                 /* models.json 根（数组），整个文件在内存里 */
static ULONG_PTR g_gp_token;

/* 说明区（父窗口直接绘制，不用控件，杜绝文字糊底/重叠） */
static const wchar_t *desc_label[3] = {L"作用：", L"用法：", L"提醒："};
static const wchar_t *desc_body[3] = {
    L"给 WorkBuddy 软件中「设置 → 模型 → 自定义模型」里的模型，起一个自己喜欢的显示名字。",
    L"只动「显示名」输入框和上面的地址；点「保 存」写回文件，回 WorkBuddy 看模型列表，约 1 秒生效。",
    L"在这里改过名字的模型，别再回 WorkBuddy 界面里点「修改」，一点就把名字打回原样。",
};
static int g_dh[3];                   /* （保留）说明行高 */
static int g_scroll, g_scroll_max;    /* 模型区滚动位置 / 最大滚动量 */
static int g_list_top, g_list_bottom; /* 模型卡片区内容范围 */
static RECT g_kidrect[512];           /* 每个子控件的原始位置（滚动前） */
static BOOL g_kidscroll[512];         /* 该子控件是否随模型区滚动 */

/* 动画帧 */
static GpImage **g_frames; static UINT g_nframes, g_fw, g_fh;
static UINT g_idx;

#ifdef MFPLAY_VER
/* 原视频背景：Source Reader 逐帧解码，GDI 自己画（控件照常浮在上面） */
static IMFSourceReader *g_reader;      /* 解码器 */
static unsigned char *g_vbuf;          /* 当前帧像素（RGB32，顶朝下） */
static int g_vw, g_vh, g_vstride;      /* 视频宽、高、每行字节数 */
static BITMAPINFOHEADER g_vbi;         /* DIB 头 */
static long g_vreal;                   /* 解码器实际的行跨度（第一帧时探测） */
static HBITMAP g_vdib;                 /* 视频帧 DIB 节（像素直接写进来） */
static void *g_vdibbits;
static GpImage *g_vimg;                /* 当前帧的 GDI+ 位图（高质量缩放用） */
#endif

/* ---------------- 工具函数 ---------------- */
static wchar_t *utf8_to_wide(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static char *wide_to_utf8(const wchar_t *s)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    char *c = (char *)malloc((size_t)n);
    if (c) WideCharToMultiByte(CP_UTF8, 0, s, -1, c, n, NULL, NULL);
    return c;
}

static unsigned char *read_file_bin(const wchar_t *path, long *out_len)
{
    FILE *f = _wfopen(path, L"rb");
    unsigned char *buf;
    long len;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0) { fclose(f); return NULL; }
    buf = (unsigned char *)malloc((size_t)len + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf); fclose(f); return NULL;
    }
    buf[len] = 0;
    fclose(f);
    *out_len = len;
    return buf;
}

static BOOL write_file_bin(const wchar_t *path, const char *data, size_t len)
{
    FILE *f = _wfopen(path, L"wb");
    if (!f) return FALSE;
    if (fwrite(data, 1, len, f) != len) { fclose(f); return FALSE; }
    fclose(f);
    return TRUE;
}

/* 默认配置路径：~/.workbuddy/models.json */
static void default_model_path(wchar_t *buf, size_t cap)
{
    wchar_t *home = _wgetenv(L"USERPROFILE");
    if (!home) home = _wgetenv(L"HOME");
    if (home)
        _snwprintf(buf, cap, L"%s\\.workbuddy\\models.json", home);
    else
        _snwprintf(buf, cap, L"models.json");
}

static void config_dir(wchar_t *buf, size_t cap)
{
    wchar_t *appdata = _wgetenv(L"APPDATA");
    if (appdata)
        _snwprintf(buf, cap, L"%s\\%s", appdata, APP_NAME);
    else
        default_model_path(buf, cap); /* 兜底：同名文件所在目录 */
}

/* 首次使用：默认地址找不到 models.json 时自动生成一份带示例的，
   别人拿到软件打开就有东西看，知道这文件是干嘛的 */
static void ensure_sample_models(void)
{
    static const char sample[] =
        "[\r\n"
        "  {\r\n"
        "    \"id\": \"deepseek-chat\",\r\n"
        "    \"name\": \"示例：这就是显示名，改成你喜欢的，改完点保存\",\r\n"
        "    \"url\": \"https://api.deepseek.com/v1\",\r\n"
        "    \"apiKey\": \"在这里填你的密钥\"\r\n"
        "  },\r\n"
        "  {\r\n"
        "    \"id\": \"example-model\",\r\n"
        "    \"name\": \"示例2：不需要的条目可以删掉\",\r\n"
        "    \"url\": \"https://example.com/v1\",\r\n"
        "    \"apiKey\": \"\"\r\n"
        "  }\r\n"
        "]\r\n";
    wchar_t dir[1024], *slash;

    if (GetFileAttributesW(g_path) != INVALID_FILE_ATTRIBUTES)
        return;                        /* 文件已存在（老用户/装了 WorkBuddy 的），别碰 */
    /* 先把上级目录 .workbuddy 建出来（新电脑上可能还没有） */
    _snwprintf(dir, 1024, L"%s", g_path);
    slash = wcsrchr(dir, L'\\');
    if (slash) {
        *slash = 0;
        CreateDirectoryW(dir, NULL);   /* 已存在也没关系，失败忽略 */
    }
    write_file_bin(g_path, sample, sizeof(sample) - 1);
}

static void load_config(void)
{
    wchar_t dir[1024], cpath[1200];
    long len;
    unsigned char *bin;
    cJSON *root, *p;
    wchar_t *w;

    config_dir(dir, 1024);
    _snwprintf(cpath, 1200, L"%s\\config.json", dir);
    default_model_path(g_path, 1024);              /* 先给默认值 */
    bin = read_file_bin(cpath, &len);
    if (!bin) return;
    root = cJSON_ParseWithLength((const char *)bin, (size_t)len);
    free(bin);
    if (!root) return;
    p = cJSON_GetObjectItemCaseSensitive(root, "path");
    if (cJSON_IsString(p) && p->valuestring[0]) {
        w = utf8_to_wide(p->valuestring);
        if (w) {
            if (GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES)
                _snwprintf(g_path, 1024, L"%s", w);
            free(w);
        }
    }
    cJSON_Delete(root);
}

static void save_config(void)
{
    wchar_t dir[1024], cpath[1200];
    char *utf8;
    cJSON *root;
    char *out;
    size_t slen, i, need, j;
    char *clean;

    config_dir(dir, 1024);
    CreateDirectoryW(dir, NULL);                   /* 已存在也无妨 */
    _snwprintf(cpath, 1200, L"%s\\config.json", dir);
    root = cJSON_CreateObject();
    if (!root) return;
    utf8 = wide_to_utf8(g_path);
    cJSON_AddStringToObject(root, "path", utf8 ? utf8 : "");
    free(utf8);
    out = cJSON_Print(root);
    cJSON_Delete(root);
    if (!out) return;
    slen = strlen(out);
    /* cJSON 用 \t 缩进，统一换成两个空格，贴近 WorkBuddy 原文件格式 */
    need = 0;
    for (i = 0; i < (int)slen; i++) need += (out[i] == '\t') ? 2 : 1;
    clean = (char *)malloc(need + 1);
    j = 0;
    for (i = 0; i < (int)slen; i++) {
        if (out[i] == '\t') { clean[j++] = ' '; clean[j++] = ' '; }
        else clean[j++] = out[i];
    }
    clean[j] = 0;
    write_file_bin(cpath, clean, strlen(clean));
    free(clean);
    free(out);
}

/* 读 models.json，成功返回 cJSON 数组（调用方接管），失败返回 NULL 并填错误 */
static cJSON *load_models(const wchar_t *path, wchar_t *err, size_t errcap)
{
    long len;
    unsigned char *bin;
    const unsigned char *p;
    cJSON *root, *item;
    int i, n;

    bin = read_file_bin(path, &len);
    if (!bin) {
        _snwprintf(err, errcap, L"打开失败：这个地址找不到文件。");
        return NULL;
    }
    p = bin;
    if (len >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) {  /* 跳过 BOM */
        p += 3; len -= 3;
    }
    root = cJSON_ParseWithLength((const char *)p, (size_t)len);
    free(bin);
    if (!root) {
        _snwprintf(err, errcap, L"文件内容不是合法的 JSON。");
        return NULL;
    }
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        _snwprintf(err, errcap, L"文件里没有模型条目。");
        return NULL;
    }
    n = cJSON_GetArraySize(root);
    if (n <= 0) {
        cJSON_Delete(root);
        _snwprintf(err, errcap, L"文件里没有模型条目。");
        return NULL;
    }
    i = 0;
    cJSON_ArrayForEach(item, root) {
        cJSON *jid = cJSON_GetObjectItemCaseSensitive(item, "id");
        if (!cJSON_IsString(jid) || !jid->valuestring[0]) {
            cJSON_Delete(root);
            _snwprintf(err, errcap, L"第 %d 条的调用名(id)是空的。", i + 1);
            return NULL;
        }
        i++;
    }
    return root;
}

/* 容器的消息转发：模型卡片都放在容器里，按钮点击等事件要转给主窗口处理 */
static LRESULT CALLBACK hostproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
    case WM_VSCROLL:
    case WM_HSCROLL:
    case WM_MOUSEWHEEL:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC:
    case WM_DRAWITEM:
    case WM_MEASUREITEM:
    case WM_DELETEITEM:
        return SendMessageW(g_main, msg, wp, lp);
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---------------- 控件辅助 ---------------- */
static void add_child(const wchar_t *cls, const wchar_t *text, DWORD style,
                      int x, int y, int w, int h, int cid, HFONT font, BOOL scroll)
{
    HWND parent = scroll ? g_listhost : g_main;
    int cy = scroll ? (y - g_list_top) : y;   /* 容器里的子控件用容器内坐标 */
    HWND hc = CreateWindowExW(0, cls, text, style, x, cy, w, h,
                              parent, (HMENU)(INT_PTR)cid, g_hinst, NULL);
    if (hc) {
        SendMessageW(hc, WM_SETFONT, (WPARAM)(font ? font : g_font), TRUE);
        if (g_nchild < 512) {
            g_child[g_nchild] = hc;
            g_kidrect[g_nchild].left = x;
            g_kidrect[g_nchild].top = y;
            g_kidrect[g_nchild].right = x + w;
            g_kidrect[g_nchild].bottom = y + h;
            g_kidscroll[g_nchild] = scroll;
            g_nchild++;
        }
    }
}

static void destroy_children(void)
{
    int i;
    for (i = 0; i < g_nchild; i++) DestroyWindow(g_child[i]);
    g_nchild = 0;
    g_nmodels = 0;
    g_list_bottom = 0;
    if (g_listhost) {
        DestroyWindow(g_listhost);
        g_listhost = NULL;
    }
    if (g_sb) {
        DestroyWindow(g_sb);
        g_sb = NULL;
    }
}

static void get_window_text_dup(HWND h, wchar_t **out)
{
    int n = GetWindowTextLengthW(h) + 1;
    wchar_t *buf = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    GetWindowTextW(h, buf, n);
    *out = buf;
}

static int content_top(void)
{
    return (LAYOUT == LAY_WHITE) ? 20 : 106;
}

static void reposition_status(void)
{
    RECT rc;
    GetClientRect(g_main, &rc);
    MoveWindow(g_status, 28, rc.bottom - 38, rc.right - 56, 20, TRUE);
}

static void set_status(const wchar_t *text, BOOL err)
{
    g_status_err = err;
    SetWindowTextW(g_status, text);
    InvalidateRect(g_status, NULL, TRUE);
}

/* 地址行 y 位置：说明三行排完稍留空隙就是地址行 */
static int addr_row_y(void)
{
    return (LAYOUT == LAY_WHITE) ? 122 : 142;
}

/* 模型卡片区从哪一行开始：地址行 + 按钮行 */
static int layout_list_top(void)
{
    return addr_row_y() + 84;
}

/* 一张模型卡的高度和间隔（内部行距拉开，不挤） */
#define CARD_H    126
#define CARD_PITCH 132

/* 把模型区的子控件按当前滚动量挪到位（容器内坐标） */
static void apply_scroll(void)
{
    int i;
    for (i = 0; i < g_nchild; i++)
        if (g_kidscroll[i] && g_child[i])
            MoveWindow(g_child[i],
                       g_kidrect[i].left,
                       g_kidrect[i].top - g_list_top - g_scroll,
                       g_kidrect[i].right - g_kidrect[i].left,
                       g_kidrect[i].bottom - g_kidrect[i].top, TRUE);
}

/* 算滚动条：模型内容比可视区高才在右侧出滑块 */
static void update_scroll(void)
{
    RECT rc;
    SCROLLINFO si;
    int view_h, content_h;

    if (!g_main || !g_list_bottom) return;
    GetClientRect(g_main, &rc);
    view_h = rc.bottom - 48 - g_list_top;
    if (view_h < 0) view_h = 0;
    content_h = g_list_bottom - g_list_top;
    g_scroll_max = content_h > view_h ? content_h - view_h : 0;
    if (g_scroll > g_scroll_max) g_scroll = g_scroll_max;
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = content_h;
    si.nPage = view_h > 0 ? (UINT)view_h : 1;
    si.nPos = g_scroll;
    if (g_sb) {
        SetScrollInfo(g_sb, SB_CTL, &si, TRUE);
        MoveWindow(g_sb, rc.right - 48, g_list_top, 16, view_h, TRUE);
        ShowWindow(g_sb, g_scroll_max > 0 ? SW_SHOWNOACTIVATE : SW_HIDE);
    }
    if (g_listhost)
        MoveWindow(g_listhost, 0, g_list_top, rc.right, view_h, TRUE);
    apply_scroll();
}

static void build_ui(void)
{
    int y, i, cw, card_w;
    cJSON *item;

    destroy_children();
    g_list_top = layout_list_top();
    {
        RECT rc;
        GetClientRect(g_main, &rc);
        cw = rc.right;
    }
    card_w = cw - 56;                     /* 卡片左右到窗口边各 28px，对称 */
    /* 模型区容器：滚出范围的卡片会被裁掉，不会盖住顶部的固定区 */
    {
        RECT rc;
        GetClientRect(g_main, &rc);
        g_listhost = CreateWindowExW(0, L"STATIC", L"",
                                     WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                                     0, g_list_top, rc.right,
                                     rc.bottom - 48 - g_list_top,
                                     g_main, NULL, g_hinst, NULL);
        if (!g_listhost) return;
        SetWindowLongPtrW(g_listhost, GWLP_WNDPROC, (LONG_PTR)hostproc);
        /* 模型区右侧滑块：只滚模型卡片，不贴窗口边，顶部固定区不受影响 */
        g_sb = CreateWindowExW(0, L"SCROLLBAR", L"",
                               WS_CHILD | WS_VISIBLE | SBS_VERT,
                               0, 0, 0, 0, g_main, NULL, g_hinst, NULL);
    }
    y = addr_row_y();
    /* 配置文件地址行 */
    add_child(L"STATIC", L"配置文件地址：", WS_CHILD | WS_VISIBLE, 28, y + 2, 110, 24, 0, NULL, FALSE);
    add_child(L"EDIT", g_path, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP,
              140, y, 450, 26, ID_ADDR, NULL, FALSE);
    g_addr = g_child[g_nchild - 1];
    add_child(L"BUTTON", L"浏览…", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
              598, y - 1, 76, 28, ID_BROWSE, NULL, FALSE);
    add_child(L"BUTTON", L"切换", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
              682, y - 1, 86, 28, ID_SWITCH, NULL, FALSE);
    /* 操作按钮 */
    y += 40;
    add_child(L"BUTTON", L"保 存", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
              28, y, 120, 34, ID_SAVE, NULL, FALSE);
    add_child(L"BUTTON", L"重新加载", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
              156, y, 120, 34, ID_RELOAD, NULL, FALSE);
    /* 模型卡片（整块随右侧滑块滚动，放在容器里） */
    y += 44;
    i = 0;
    cJSON_ArrayForEach(item, g_root) {
        wchar_t grp[64];
        cJSON *name, *jid, *url, *key;
        wchar_t *w;
        wchar_t line[900];

        _snwprintf(grp, 64, L"模型 %d", i + 1);
        add_child(L"BUTTON", grp, WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 28, y, card_w, CARD_H, 0, NULL, TRUE);
        add_child(L"STATIC", L"显示名：", WS_CHILD | WS_VISIBLE, 44, y + 28, 64, 22, 0, NULL, TRUE);
        name = cJSON_GetObjectItemCaseSensitive(item, "name");
        w = (cJSON_IsString(name) && name->valuestring) ? utf8_to_wide(name->valuestring) : NULL;
        add_child(L"EDIT", w ? w : L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP,
                  112, y + 24, card_w - 168, 26, ID_EDIT0 + i, NULL, TRUE);
        free(w);
        if (g_nmodels < MAX_MODELS) g_edit[g_nmodels++] = g_child[g_nchild - 1];
        jid = cJSON_GetObjectItemCaseSensitive(item, "id");
        w = (cJSON_IsString(jid) && jid->valuestring) ? utf8_to_wide(jid->valuestring) : NULL;
        _snwprintf(line, 900, L"调用名（不许改）：%s", w ? w : L"");
        add_child(L"STATIC", line, WS_CHILD | WS_VISIBLE, 44, y + 62, card_w - 86, 18, 0, g_font_small, TRUE);
        free(w);
        url = cJSON_GetObjectItemCaseSensitive(item, "url");
        w = (cJSON_IsString(url) && url->valuestring) ? utf8_to_wide(url->valuestring) : NULL;
        _snwprintf(line, 900, L"接口：%s", w ? w : L"");
        add_child(L"STATIC", line, WS_CHILD | WS_VISIBLE, 44, y + 84, card_w - 86, 18, 0, g_font_small, TRUE);
        free(w);
        key = cJSON_GetObjectItemCaseSensitive(item, "apiKey");
        w = (cJSON_IsString(key) && key->valuestring) ? utf8_to_wide(key->valuestring) : NULL;
        if (w && wcslen(w) > 10) {
            wchar_t shortk[32];
            _snwprintf(shortk, 32, L"%.*s...%s", 6, w, w + wcslen(w) - 4);
            _snwprintf(line, 900, L"密钥：%s", shortk);
        } else {
            _snwprintf(line, 900, L"密钥：%s", w ? w : L"");
        }
        add_child(L"STATIC", line, WS_CHILD | WS_VISIBLE, 44, y + 106, card_w - 86, 16, 0, g_font_small, TRUE);
        free(w);
        y += CARD_PITCH;
        i++;
    }
    g_list_bottom = y;
    g_status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                               28, 100, 744, 20, g_main, NULL, g_hinst, NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);
    if (g_nchild < 512) {
        g_child[g_nchild] = g_status;
        g_kidrect[g_nchild].left = g_kidrect[g_nchild].top = 0;
        g_kidrect[g_nchild].right = g_kidrect[g_nchild].bottom = 0;
        g_kidscroll[g_nchild] = FALSE;
        g_nchild++;
    }
    reposition_status();
    update_scroll();
}

/* ---------------- 动作 ---------------- */
static void on_browse(void)
{
    wchar_t *cur;
    wchar_t buf[1024];
    OPENFILENAMEW ofn;

    get_window_text_dup(g_addr, &cur);
    _snwprintf(buf, 1024, L"%s", cur && cur[0] ? cur : g_path);
    free(cur);
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_main;
    ofn.lpstrFilter = L"JSON 配置文件\0*.json\0所有文件\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = 1024;
    ofn.lpstrTitle = L"选择模型配置文件";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn))
        SetWindowTextW(g_addr, buf);
}

static void on_reload(void)
{
    wchar_t err[512];
    cJSON *root;
    cJSON *old = g_root;

    root = load_models(g_path, err, 512);
    if (!root) {
        set_status(err, TRUE);
        return;
    }
    g_root = root;
    build_ui();
    cJSON_Delete(old);
    _snwprintf(err, 512, L"已重新加载，共 %d 条模型。", cJSON_GetArraySize(g_root));
    set_status(err, FALSE);
}

static void on_switch(void)
{
    wchar_t *text, *p;
    wchar_t err[512];
    cJSON *root, *old;

    get_window_text_dup(g_addr, &text);
    if (!text) return;
    p = text;
    while (*p == L' ' || *p == L'\t') p++;
    if (!p[0] || GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) {
        free(text);
        set_status(L"切换失败：这个地址找不到文件，检查一下路径。", TRUE);
        return;
    }
    root = load_models(p, err, 512);
    if (!root) {
        free(text);
        set_status(err, TRUE);
        return;
    }
    _snwprintf(g_path, 1024, L"%s", p);
    free(text);
    save_config();
    old = g_root;
    g_root = root;
    build_ui();
    cJSON_Delete(old);
    _snwprintf(err, 512, L"已切换到：%s，共 %d 条模型。", g_path, cJSON_GetArraySize(g_root));
    set_status(err, FALSE);
}

static void on_save(void)
{
    int i, n;
    cJSON *item;
    wchar_t err[1024];
    char *out;
    size_t j, outlen, need;
    char *clean;
    wchar_t bakpath[1200];
    cJSON *check;
    unsigned char *bin;
    long blen;

    n = cJSON_GetArraySize(g_root);
    i = 0;
    cJSON_ArrayForEach(item, g_root) {
        wchar_t *text;
        char *utf8;
        cJSON *nm, *jid;

        jid = cJSON_GetObjectItemCaseSensitive(item, "id");
        if (!cJSON_IsString(jid) || !jid->valuestring[0]) {
            _snwprintf(err, 1024, L"保存失败：第 %d 条的调用名(id)是空的。", i + 1);
            set_status(err, TRUE);
            return;
        }
        if (i < g_nmodels && g_edit[i]) {
            get_window_text_dup(g_edit[i], &text);
            utf8 = wide_to_utf8(text ? text : L"");
            free(text);
            nm = cJSON_GetObjectItemCaseSensitive(item, "name");
            if (nm && cJSON_IsString(nm))
                cJSON_SetValuestring(nm, utf8);
            else
                cJSON_AddStringToObject(item, "name", utf8);
            free(utf8);
        }
        i++;
    }
    /* 备份 */
    _snwprintf(bakpath, 1200, L"%s.bak", g_path);
    CopyFileW(g_path, bakpath, FALSE);
    /* 写回 */
    out = cJSON_Print(g_root);
    if (!out) {
        set_status(L"保存失败：内部生成 JSON 失败（原文件没动）。", TRUE);
        return;
    }
    outlen = strlen(out);
    need = 0;
    for (j = 0; j < outlen; j++) need += (out[j] == '\t') ? 2 : 1;
    clean = (char *)malloc(need + 1);
    need = 0;
    for (j = 0; j < outlen; j++) {
        if (out[j] == '\t') { clean[need++] = ' '; clean[need++] = ' '; }
        else clean[need++] = out[j];
    }
    clean[need] = 0;
    if (!write_file_bin(g_path, clean, need)) {
        free(clean); free(out);
        set_status(L"保存失败：文件写不进去（可能被占用）。", TRUE);
        return;
    }
    free(clean);
    free(out);
    /* 读回校验 */
    bin = read_file_bin(g_path, &blen);
    check = NULL;
    if (bin) {
        const unsigned char *q = bin;
        if (blen >= 3 && q[0] == 0xEF && q[1] == 0xBB && q[2] == 0xBF) { q += 3; blen -= 3; }
        check = cJSON_ParseWithLength((const char *)q, (size_t)blen);
        free(bin);
    }
    if (!check || !cJSON_IsArray(check) || cJSON_GetArraySize(check) != n) {
        if (check) cJSON_Delete(check);
        set_status(L"保存失败：写回后校验不通过（可用 .bak 备份恢复）。", TRUE);
        return;
    }
    cJSON_Delete(check);
    set_status(L"保存成功！已写回配置文件，回 WorkBuddy 看模型列表约 1 秒生效。原文件已自动备份成 .bak。", FALSE);
}

/* ---------------- 动画背景 ---------------- */
static void load_anim(void)
{
    UINT id = FRAME_RES_BASE;
    HRSRC hr;
    HGLOBAL hres;
    void *data;
    DWORD size;
    HGLOBAL mem;
    void *locked;
    IStream *stream;
    GpImage *img;
    UINT count = 0, cap = 40;

    if (LAYOUT == LAY_WHITE) return;              /* 纯白版不需要帧 */
    g_frames = (GpImage **)malloc(sizeof(GpImage *) * cap);
    while ((hr = FindResourceW(g_hinst, MAKEINTRESOURCEW(id), RT_RCDATA)) != NULL) {
        hres = LoadResource(g_hinst, hr);
        data = LockResource(hres);
        size = SizeofResource(g_hinst, hr);
        if (hres && data && size) {
            mem = GlobalAlloc(GMEM_MOVEABLE, size);
            if (mem) {
                locked = GlobalLock(mem);
                if (locked) {
                    memcpy(locked, data, size);
                    GlobalUnlock(mem);
                    if (S_OK == CreateStreamOnHGlobal(mem, TRUE, &stream)) {
                        if (GdipCreateBitmapFromStream(stream, &img) == 0 && img) {
                            if (count >= cap) {
                                cap *= 2;
                                g_frames = (GpImage **)realloc(g_frames, sizeof(GpImage *) * cap);
                            }
                            g_frames[count++] = img;
                            if (count == 1) {
                                UINT w = 0, h = 0;
                                GdipGetImageWidth(img, &w);
                                GdipGetImageHeight(img, &h);
                                g_fw = w; g_fh = h;
                            }
                        } else {
                            stream->lpVtbl->Release(stream);  /* 解码失败才释放流 */
                        }
                    } else {
                        GlobalFree(mem);
                    }
                }
            }
        }
        id++;
    }
    g_nframes = count;
}

/* cover / banner 绘制，mem 为双缓冲 DC */
static void paint_anim(HDC mem, int cw, int ch)
{
#ifdef MFPLAY_VER
    /* 视频帧走 GDI+ 高质量双三次插值（和图片帧版同样的绘制质量） */
    if (g_vimg && g_vw > 0 && g_vh > 0) {
        GpGraphics *gv = NULL;
        if (GdipCreateFromHDC(mem, &gv) == 0 && gv) {
            float scale = (float)cw / g_vw;
            int sw_, sh_, sx, sy;
            if ((float)ch / g_vh > scale) scale = (float)ch / g_vh;
            sw_ = (int)(cw / scale + 0.5f);
            sh_ = (int)(ch / scale + 0.5f);
            sx = (g_vw - sw_) / 2;
            sy = (g_vh - sh_) / 2;
            if (sw_ > g_vw) { sw_ = g_vw; sx = 0; }
            if (sh_ > g_vh) { sh_ = g_vh; sy = 0; }
            GdipSetInterpolationMode(gv, 5);          /* Bilinear：缩放比温和，画质接近且快一倍 */
            GdipSetPixelOffsetMode(gv, 2);
            GdipDrawImageRectRectI(gv, g_vimg, 0, 0, cw, ch, sx, sy, sw_, sh_,
                                   2, NULL, NULL, NULL);
            GdipDeleteGraphics(gv);
        }
        return;
    }
#endif
    GpGraphics *g = NULL;
    GpImage *img;

    if (GdipCreateFromHDC(mem, &g) != 0 || !g) return;
    GdipGraphicsClear(g, 0xFFFFFFFF);
    if (LAYOUT != LAY_WHITE && g_nframes > 0 && g_fw > 0 && g_fh > 0) {
        img = g_frames[g_idx % g_nframes];
        GdipSetInterpolationMode(g, 7);           /* HighQualityBicubic */
        GdipSetPixelOffsetMode(g, 2);
        if (LAYOUT == LAY_BANNER) {
            /* 顶部横幅：按宽铺满，上下裁切 */
            float scale = (float)cw / g_fw;
            int sw_ = (int)g_fw;
            int sh_ = (int)(BANNER_H / scale + 0.5f);
            int sy = ((int)g_fh - sh_) / 2;
            if (sh_ > (int)g_fh) { sh_ = (int)g_fh; sy = 0; }
            GdipDrawImageRectRectI(g, img, 0, 0, cw, BANNER_H,
                                   0, sy, sw_, sh_, 2, NULL, NULL, NULL);
            {
                GpPen *pen = NULL;
                if (GdipCreatePen1(0xFFD0D0D0, 1.0f, 2, &pen) == 0) {
                    GdipDrawLineI(g, pen, 0, BANNER_H, cw, BANNER_H);
                    GdipDeletePen(pen);
                }
            }
        } else {
            /* 全窗口 cover：目标=整窗，源=居中裁剪 */
            float scale = (float)cw / g_fw;
            if ((float)ch / g_fh > scale) scale = (float)ch / g_fh;
            int sw_ = (int)(cw / scale + 0.5f);
            int sh_ = (int)(ch / scale + 0.5f);
            int sx = ((int)g_fw - sw_) / 2;
            int sy = ((int)g_fh - sh_) / 2;
            if (sw_ > (int)g_fw) { sw_ = (int)g_fw; sx = 0; }
            if (sh_ > (int)g_fh) { sh_ = (int)g_fh; sy = 0; }
            GdipDrawImageRectRectI(g, img, 0, 0, cw, ch,
                                   sx, sy, sw_, sh_, 2, NULL, NULL, NULL);
            if (LAYOUT == LAY_GLASS || LAYOUT == LAY_CARD) {
                ARGB col = (LAYOUT == LAY_GLASS) ? 0x99FFFFFF : 0xFFFFFFFF;
                GpSolidFill *brush = NULL;
                if (GdipCreateSolidFill(col, &brush) == 0) {
                    GdipFillRectangleI(g, (GpBrush *)brush, 16, 88, cw - 32, ch - 104);
                    GdipDeleteBrush((GpBrush *)brush);
                }
                {
                    GpPen *pen = NULL;
                    if (GdipCreatePen1(0xFFDCDCDC, 1.0f, 2, &pen) == 0) {
                        GdipDrawRectangleI(g, pen, 16, 88, cw - 32, ch - 104);
                        GdipDeletePen(pen);
                    }
                }
            }
        }
    }
    GdipDeleteGraphics(g);
}

/* ---------------- 说明区（父窗口直接画：粗标签+同行正文，无底色不重叠） ---------------- */
static void paint_desc(HDC mem, int cw, int ch)
{
    int y0 = (LAYOUT == LAY_WHITE) ? 24 : 34;
    int pitch = (LAYOUT == LAY_WHITE) ? 32 : 34;   /* 三行均匀铺开，行距一致 */
    int i;
    HFONT old;

    (void)ch;
    SetBkMode(mem, TRANSPARENT);
    old = (HFONT)SelectObject(mem, g_font_bold);
    for (i = 0; i < 3; i++) {
        RECT lr, br;
        int y = y0 + i * pitch;
        COLORREF fg;
        lr.left = 36; lr.top = y; lr.right = 100; lr.bottom = y + 22;
        br.left = 104; br.top = y; br.right = cw - 44; br.bottom = y + 22;
        /* 正文本色 */
        fg = RGB(25, 25, 25);
        SetTextColor(mem, fg);
        DrawTextW(mem, desc_label[i], -1, &lr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        SelectObject(mem, g_font_small);
        SetTextColor(mem, RGB(60, 60, 60));
        DrawTextW(mem, desc_body[i], -1, &br,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SelectObject(mem, g_font_bold);
    }
    SelectObject(mem, old);
}

/* ---------------- 原视频背景：Source Reader 逐帧解码 ---------------- */
#ifdef MFPLAY_VER

static const GUID GID_NULL = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

/* 调试日志：记录初始化步骤和时间戳（定位播放问题用） */
static void vlog(const char *what, HRESULT hr)
{
    FILE *f;
    wchar_t dir[1024], path[1200];

    config_dir(dir, 1024);
    _snwprintf(path, 1200, L"%s\\video.log", dir);
    f = _wfopen(path, L"ab");          /* 中文路径必须用宽字符版 fopen */
    if (!f) return;
    fprintf(f, "[%lu ms] %s hr=0x%08lX\r\n", (unsigned long)GetTickCount(), what, (unsigned long)hr);
    fclose(f);
}

/* 解下一帧；到片尾就倒回第 0 帧接着解，实现循环播放 */
static void video_next_frame(void)
{
    DWORD flags = 0, idx = 0;
    LONGLONG ts = 0;
    IMFSample *s = NULL;
    IMFMediaBuffer *mb = NULL;
    BYTE *pb;
    DWORD cb;
    HRESULT hr;
    PROPVARIANT var;

    if (!g_reader || !g_vdibbits) return;
    hr = g_reader->lpVtbl->ReadSample(g_reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                      &idx, &flags, &ts, &s);
    if (hr != S_OK) return;
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {         /* 播完 → 倒回去重播 */
        PropVariantInit(&var);
        var.vt = VT_I8;
        var.hVal.QuadPart = 0;
        g_reader->lpVtbl->SetCurrentPosition(g_reader, &GID_NULL, &var);
        if (s) { s->lpVtbl->Release(s); s = NULL; }
        hr = g_reader->lpVtbl->ReadSample(g_reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                          &idx, &flags, &ts, &s);
        if (hr != S_OK) return;
    }
    if (!s) return;
    if (S_OK == s->lpVtbl->ConvertToContiguousBuffer(s, &mb)) {
        if (S_OK == mb->lpVtbl->Lock(mb, &pb, NULL, &cb)) {
            if (g_vreal == 0) {
                /* 用第一帧的实际字节数反推行跨度：解码器常把行对齐到 16/32/64 字节，
                   媒体类型里标的 DEFAULT_STRIDE 不一定准 */
                static const DWORD aligns[] = {1, 4, 8, 16, 32, 64, 128};
                int i2;
                DWORD rows;
                g_vreal = (long)g_vw * 4;
                for (i2 = 0; i2 < 7; i2++) {
                    rows = ((DWORD)g_vh + aligns[i2] - 1) / aligns[i2] * aligns[i2];
                    if (cb % rows == 0 && (cb / rows) % 4 == 0 &&
                        (long)(cb / rows) >= (long)g_vw * 4) {
                        g_vreal = (long)(cb / rows);
                        break;
                    }
                }
                vlog("real stride", (HRESULT)g_vreal);
            }
            {
                int y;
                size_t w4 = (size_t)g_vw * 4;
                for (y = 0; y < g_vh; y++)
                    memcpy((unsigned char *)g_vdibbits + (size_t)y * w4,
                           pb + (size_t)y * g_vreal, w4);
            }
            /* 转成 GDI+ 位图，绘制时走高质量双三次插值（和图片帧版一致） */
            {
                GpImage *img = NULL;
                if (GdipCreateBitmapFromHBITMAP(g_vdib, NULL, &img) == 0 && img) {
                    if (g_vimg) GdipDisposeImage(g_vimg);
                    g_vimg = img;
                }
            }
            InvalidateRect(g_main, NULL, FALSE);         /* 解好了，请求重画 */
            mb->lpVtbl->Unlock(mb);
        }
        mb->lpVtbl->Release(mb);
    }
    s->lpVtbl->Release(s);
}

typedef HRESULT (WINAPI *FN_MFStartup)(ULONG, DWORD);
typedef HRESULT (WINAPI *FN_MFCreateMediaType)(IMFMediaType **);
typedef HRESULT (WINAPI *FN_MFCreateAttributes)(IMFAttributes **, UINT32);
typedef HRESULT (WINAPI *FN_MFCreateSourceReaderFromURL)(LPCWSTR, IMFAttributes *, IMFSourceReader **);

static void start_video(void)
{
    wchar_t dir[1024], vpath[1200];
    HRSRC hr;
    HGLOBAL hres;
    void *data;
    DWORD size;
    HMODULE mfplat, mfrw;
    FN_MFStartup fnMFStartup;
    FN_MFCreateMediaType fnMFCreateMediaType;
    FN_MFCreateAttributes fnMFCreateAttributes;
    FN_MFCreateSourceReaderFromURL fnMFCreateReader;
    HANDLE cf;
    BOOL need_write = TRUE;
    LARGE_INTEGER li;
    HRESULT hrr;

    /* 1. 从 exe 资源里把 mp4 拷到配置目录（解码器只认文件） */
    hr = FindResourceW(g_hinst, MAKEINTRESOURCEW(RES_VIDEO), RT_RCDATA);
    if (!hr) { vlog("find resource fail", E_FAIL); return; }
    size = SizeofResource(g_hinst, hr);
    hres = LoadResource(g_hinst, hr);
    data = LockResource(hres);
    if (!hres || !data || !size) { vlog("lock resource fail", E_FAIL); return; }
    config_dir(dir, 1024);
    CreateDirectoryW(dir, NULL);
    _snwprintf(vpath, 1200, L"%s\\bg.mp4", dir);
    cf = CreateFileW(vpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (cf != INVALID_HANDLE_VALUE) {
        if (GetFileSizeEx(cf, &li) && li.QuadPart == (LONGLONG)size)
            need_write = FALSE;               /* 已是同一份，跳过拷贝加快启动 */
        CloseHandle(cf);
    }
    if (need_write && !write_file_bin(vpath, (const char *)data, size)) {
        vlog("write mp4 fail", E_FAIL);
        return;
    }

    /* 2. COM + Media Foundation 解码链 */
    if (S_OK != CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)) {
        vlog("CoInitialize fail", E_FAIL);
        return;
    }
    mfplat = LoadLibraryW(L"mfplat.dll");
    mfrw = LoadLibraryW(L"mfreadwrite.dll");
    if (!mfplat || !mfrw) { vlog("dll load fail", E_FAIL); return; }
    fnMFStartup = (FN_MFStartup)GetProcAddress(mfplat, "MFStartup");
    fnMFCreateMediaType = (FN_MFCreateMediaType)GetProcAddress(mfplat, "MFCreateMediaType");
    fnMFCreateAttributes = (FN_MFCreateAttributes)GetProcAddress(mfplat, "MFCreateAttributes");
    fnMFCreateReader = (FN_MFCreateSourceReaderFromURL)GetProcAddress(mfrw, "MFCreateSourceReaderFromURL");
    if (!fnMFStartup || !fnMFCreateMediaType || !fnMFCreateAttributes || !fnMFCreateReader) {
        vlog("proc addr fail", E_FAIL);
        return;
    }
    hrr = fnMFStartup(MF_VERSION, 0);
    vlog("MFStartup", hrr);
    if (hrr != S_OK) return;
    /* 开启视频处理：允许解码链自动插入颜色转换器（NV12 → RGB32） */
    {
        IMFAttributes *attrs = NULL;
        if (fnMFCreateAttributes(&attrs, 1) == S_OK && attrs) {
            attrs->lpVtbl->SetUINT32(attrs, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
            hrr = fnMFCreateReader(vpath, attrs, &g_reader);
            attrs->lpVtbl->Release(attrs);
        } else {
            hrr = fnMFCreateReader(vpath, NULL, &g_reader);   /* 开关拿不到就裸建 */
        }
    }
    vlog("CreateSourceReader", hrr);
    if (hrr != S_OK || !g_reader) return;

    /* 3. 要 RGB32 像素输出（MF 自动插入颜色转换器） */
    {
        IMFMediaType *mt = NULL;
        if (fnMFCreateMediaType(&mt) != S_OK || !mt) {
            vlog("CreateMediaType fail", E_FAIL);
            return;
        }
        mt->lpVtbl->SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        mt->lpVtbl->SetGUID(mt, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
        hrr = g_reader->lpVtbl->SetCurrentMediaType(g_reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, mt);
        vlog("SetMediaType RGB32", hrr);
        mt->lpVtbl->Release(mt);
        if (hrr != S_OK) return;
    }

    /* 4. 拿视频尺寸和行跨度，分配帧缓冲 */
    {
        IMFMediaType *cur = NULL;
        UINT64 fsz = 0;
        if (g_reader->lpVtbl->GetCurrentMediaType(g_reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &cur) == S_OK && cur) {
            cur->lpVtbl->GetUINT64(cur, &MF_MT_FRAME_SIZE, &fsz);
            g_vw = (int)(fsz >> 32);
            g_vh = (int)(fsz & 0xFFFFFFFF);
            if (cur->lpVtbl->GetUINT32(cur, &MF_MT_DEFAULT_STRIDE, &g_vstride) != S_OK)
                g_vstride = g_vw * 4;         /* 没给跨度就按 4 字节/像素 */
            cur->lpVtbl->Release(cur);
        }
        if (g_vw <= 0 || g_vh <= 0 || g_vstride == 0) {
            vlog("get size fail", E_FAIL);
            return;
        }
    }
    ZeroMemory(&g_vbi, sizeof(g_vbi));
    g_vbi.biSize = sizeof(BITMAPINFOHEADER);
    g_vbi.biWidth = g_vw;
    g_vbi.biPlanes = 1;
    g_vbi.biBitCount = 32;
    g_vbi.biCompression = BI_RGB;
    g_vbi.biHeight = -g_vh;               /* DIB 节固定顶朝下，行跨度用探测值逐行拷 */
    {
        HDC tdc = GetDC(g_main);
        g_vdib = CreateDIBSection(tdc, (const BITMAPINFO *)&g_vbi, DIB_RGB_COLORS,
                                  &g_vdibbits, NULL, 0);
        ReleaseDC(g_main, tdc);
    }
    if (!g_vdib || !g_vdibbits) { vlog("dib fail", E_FAIL); return; }
    vlog("video init ok", (HRESULT)((g_vw << 16) | (g_vh & 0xFFFF)));
    vlog("stride", (HRESULT)g_vstride);

    /* 5. 先解出第一帧（窗口一打开就有画面），再挂 24fps 定时器 */
    video_next_frame();
    SetTimer(g_main, TIMER_ANIM, 41, NULL);
}

static void stop_video(void)
{
    KillTimer(g_main, TIMER_ANIM);
    if (g_reader) {
        g_reader->lpVtbl->Release(g_reader);
        g_reader = NULL;
    }
    if (g_vimg) {
        GdipDisposeImage(g_vimg);
        g_vimg = NULL;
    }
    if (g_vdib) {
        DeleteObject(g_vdib);
        g_vdib = NULL;
    }
}
#endif /* MFPLAY_VER */

/* ---------------- 消息处理 ---------------- */
static LRESULT CALLBACK wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND: {
        int cid = LOWORD(wp), code = HIWORD(wp);
        if (code == 0) {
            if (cid == ID_SAVE) on_save();
            else if (cid == ID_RELOAD) on_reload();
            else if (cid == ID_BROWSE) on_browse();
            else if (cid == ID_SWITCH) on_switch();
        }
        return 0;
    }
    case WM_SIZE:
        if (hwnd == g_main) {
            reposition_status();
            update_scroll();
        }
        return 0;
    case WM_VSCROLL: {
        RECT rc;
        int view_h, pos = g_scroll;
        GetClientRect(hwnd, &rc);
        view_h = rc.bottom - 48 - g_list_top;
        if (view_h < 40) view_h = 40;
        switch (LOWORD(wp)) {
        case SB_PAGEUP:      pos -= view_h; break;
        case SB_PAGEDOWN:    pos += view_h; break;
        case SB_LINEUP:      pos -= 40; break;
        case SB_LINEDOWN:    pos += 40; break;
        case SB_TOP:         pos = 0; break;
        case SB_BOTTOM:      pos = g_scroll_max; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK:  pos = HIWORD(wp); break;
        }
        if (pos < 0) pos = 0;
        if (pos > g_scroll_max) pos = g_scroll_max;
        if (pos != g_scroll) {
            g_scroll = pos;
            update_scroll();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = (int)(short)HIWORD(wp);
        if (g_scroll_max > 0) {
            int pos = g_scroll - delta / WHEEL_DELTA * 60;
            if (pos < 0) pos = 0;
            if (pos > g_scroll_max) pos = g_scroll_max;
            if (pos != g_scroll) {
                g_scroll = pos;
                update_scroll();
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (g_gh_img && PtInRect(&g_gh_rect, pt))
            ShellExecuteW(hwnd, L"open", GH_URL, NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }
    case WM_SETCURSOR:
        if ((HWND)wp == hwnd && g_gh_img) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (PtInRect(&g_gh_rect, pt)) {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        mmi->ptMinTrackSize.x = 820;   /* 说明文字按这个宽度排的，再窄会挤 */
        mmi->ptMinTrackSize.y = 320;
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        int cw, ch;
        HDC mem;
        HBITMAP bmp, old;

        GetClientRect(hwnd, &rc);
        cw = rc.right; ch = rc.bottom;
        mem = CreateCompatibleDC(hdc);
        bmp = CreateCompatibleBitmap(hdc, cw, ch);
        old = (HBITMAP)SelectObject(mem, bmp);
        paint_anim(mem, cw, ch);
        paint_gh(mem, cw, ch);          /* 猫先画：说明文字画在猫上面，不会被挡 */
        paint_desc(mem, cw, ch);
        BitBlt(hdc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if ((int)wp == TIMER_ANIM) {
#ifdef MFPLAY_VER
            video_next_frame();               /* 解下一帧并请求重画（约 24fps） */
#else
            if (g_nframes > 0) {
                g_idx = (g_idx + 1) % g_nframes;
                InvalidateRect(hwnd, NULL, FALSE);
            }
#endif
        }
        return 0;
    case WM_CTLCOLOREDIT:
        /* 编辑框透明背景：视频从底下透出来（每帧视频重绘会把旧字冲掉） */
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetStockObject(NULL_BRUSH);
    case WM_CTLCOLORBTN:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetStockObject(NULL_BRUSH);
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        if ((HWND)lp == g_status)
            SetTextColor((HDC)wp, g_status_err ? RGB(192, 0, 0) : RGB(0, 112, 0));
        return (LRESULT)GetStockObject(NULL_BRUSH);
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ANIM);
#ifdef MFPLAY_VER
        stop_video();
#endif
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---------------- 入口 ---------------- */
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    MSG m;
    int w = 820, h = 448;                 /* 窗口大小定死：模型再多也不变高，靠滑块 */
    HICON hbig, hsmall;
    GdiplusStartupInput gsi;

    (void)prev; (void)cmd;
    g_hinst = hInst;
    g_font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET,
                         0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_font_small = CreateFontW(-13, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET,
                               0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_font_bold = CreateFontW(-15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                              0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    ZeroMemory(&gsi, sizeof(gsi));
    gsi.GdiplusVersion = 1;
    if (GdiplusStartup(&g_gp_token, &gsi, NULL) != 0) { /* 失败也继续，只是无动画 */ }

    load_config();
    ensure_sample_models();       /* 第一次用：没有配置文件就生成一份示例 */
    {
        wchar_t err[512];
        g_root = load_models(g_path, err, 512);
        if (!g_root)
            g_root = cJSON_CreateArray();  /* 打不开也继续，界面仍可切换地址 */
    }
#ifdef MFPLAY_VER
    /* 视频模式：播放器要等窗口创建好才能启动（需要窗口句柄），见下方 */
#else
    load_anim();
#endif
    load_gh_icon();               /* 三个正式版都要右下角的 GitHub 标志 */

    hbig = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(ICO_APP), IMAGE_ICON,
                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    hsmall = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(ICO_WIN), IMAGE_ICON,
                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = hInst;
    wc.hIcon = hbig;
    wc.hIconSm = hsmall;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = WND_CLASS;
    if (!RegisterClassExW(&wc)) return 1;

    g_main = CreateWindowExW(
        WS_EX_COMPOSITED,   /* 复合窗口：自己画背景时不闪 */
        WND_CLASS, WND_TITLE,
                             WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE,
                             GetSystemMetrics(SM_CXSCREEN) / 2 - w / 2,
                             GetSystemMetrics(SM_CYSCREEN) / 3 - 100,
                             w, h, NULL, NULL, hInst, NULL);
    if (!g_main) return 1;
    if (hbig) SendMessageW(g_main, WM_SETICON, ICON_BIG, (LPARAM)hbig);
    if (hsmall) SendMessageW(g_main, WM_SETICON, ICON_SMALL, (LPARAM)hsmall);
    build_ui();
#ifdef MFPLAY_VER
    start_video();                  /* 窗口已就绪，这里才拿得到 g_main */
#endif
    if (g_nframes > 0)
        SetTimer(g_main, TIMER_ANIM, 166, NULL);
    {
        wchar_t msg[1024];
        _snwprintf(msg, 1024, L"就绪：%s，共 %d 条模型。", g_path, cJSON_GetArraySize(g_root));
        set_status(msg, FALSE);
    }
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
