#ifndef PC_SHOT_H
#define PC_SHOT_H
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
BOOL    shot_init(void);
void    shot_shutdown(void);
/* Whole virtual screen -> JPEG (quality 60), like the Python version. */
BOOL    shot_capture_jpeg(const wchar_t *path);
/* Any rectangle of the virtual screen (screen coordinates) -> JPEG. */
BOOL    shot_capture_rect_jpeg(const wchar_t *path, int x, int y, int w, int h);
/* Load an image scaled to fit maxw x maxh (never enlarged). Caller DeleteObject()s. */
HBITMAP shot_load_thumb(const wchar_t *path, int maxw, int maxh, int *outw, int *outh);
#ifdef __cplusplus
}
#endif
#endif
