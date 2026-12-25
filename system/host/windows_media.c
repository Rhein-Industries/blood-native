/* Ported from nsh crates/nsh-platform-windows/src/media_session.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
 * What the app plays, for the player of Windows and the media keys: Windows.Media.SystemMediaTransportControls. */
#include "windows_host.h"
#include <stdlib.h>

#define CALL STDMETHODCALLTYPE
#define INSPECTABLE ObjectVtbl unknown; void *inspect[3]
#define SLOTS(name, n) void *name[n]
typedef struct Controls Controls;
struct Controls {
    const struct {
        INSPECTABLE;
        SLOTS(a, 1);
        HRESULT(CALL *put_PlaybackStatus)(Controls *, int);
        HRESULT(CALL *get_DisplayUpdater)(Controls *, Object **);
        SLOTS(b, 2);
        HRESULT(CALL *put_IsEnabled)(Controls *, BYTE);
        SLOTS(c, 1);
        HRESULT(CALL *put_IsPlayEnabled)(Controls *, BYTE);
        SLOTS(d, 1);
        HRESULT(CALL *put_IsStopEnabled)(Controls *, BYTE);
        SLOTS(e, 1);
        HRESULT(CALL *put_IsPauseEnabled)(Controls *, BYTE);
        SLOTS(f, 14); /* recording, winding, other pieces and channels */
        HRESULT(CALL *add_ButtonPressed)(Controls *, Object *, INT64 *);
        HRESULT(CALL *remove_ButtonPressed)(Controls *, INT64);
    } *v;
};
typedef struct Updater Updater;
struct Updater {
    const struct {
        INSPECTABLE;
        SLOTS(a, 1);
        HRESULT(CALL *put_Type)(Updater *, int);
        SLOTS(b, 4);
        HRESULT(CALL *get_MusicProperties)(Updater *, Object **);
        SLOTS(c, 3);
        HRESULT(CALL *ClearAll)(Updater *);
        HRESULT(CALL *Update)(Updater *);
    } *v;
};
typedef struct Music Music;
struct Music { const struct { INSPECTABLE; SLOTS(a, 1); HRESULT(CALL *put_Title)(Music *, void *); SLOTS(b, 3); HRESULT(CALL *put_Artist)(Music *, void *); } *v; };
typedef struct Music2 Music2;
struct Music2 { const struct { INSPECTABLE; SLOTS(a, 1); HRESULT(CALL *put_AlbumTitle)(Music2 *, void *); } *v; };
typedef struct Pressed Pressed;
struct Pressed { const struct { INSPECTABLE; HRESULT(CALL *get_Button)(Pressed *, int *); } *v; };
typedef struct Interop Interop;
struct Interop { const struct { INSPECTABLE; HRESULT(CALL *GetForWindow)(Interop *, HWND, REFIID, void **); } *v; };

static const GUID id_interop = {0xddb0472d, 0xc911, 0x4a1f, {0x86, 0xd9, 0xdc, 0x3d, 0x71, 0xa9, 0x5f, 0x5a}};
static const GUID id_controls = {0x99fa3ff4, 0x1742, 0x42a6, {0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec}};
static const GUID id_music2 = {0x00368462, 0x97d3, 0x44b9, {0xb0, 0x0f, 0x00, 0x8a, 0xfc, 0xef, 0xaf, 0x18}};
static const GUID id_pressed = {0xb7f47116, 0xa56f, 0x4dc8, {0x9e, 0x11, 0x92, 0x03, 0x1f, 0x4a, 0x87, 0xc2}};
/* TypedEventHandler<SystemMediaTransportControls, SystemMediaTransportControlsButtonPressedEventArgs> */
static const GUID id_on_pressed = {0x0557e996, 0x7b23, 0x5bae, {0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4}};

enum { CAN_PLAY = 1, CAN_PAUSE = 2, CAN_STOP = 4 };
static Controls *controls;
static HWND of_window;
static INT64 token;
static LONG volatile offered; /* what the app answers to */

static void pressed(void *data, Object *args) {
    Pressed *p = NULL;
    int button = -1; /* 0 play, 1 pause, 2 stop, and others that are not offered */
    (void)data;
    if (args && SUCCEEDED(args->v->QueryInterface(args, &id_pressed, (void **)&p))) p->v->get_Button(p, &button);
    DROP(p);
    if (button < 0 || button > 2 || !(offered & 1 << button)) return;
    Out o = event(BN_TELL_MEDIA, "");
    out_u8(&o, (uint8_t)button);
    tell(&o);
}
static void nothing(void *data) { (void)data; }

static HRESULT attach(void) {
    Interop *i = NULL;
    if (controls && of_window == bn_window()) return S_OK;
    media_stop();
    HRESULT hr = rt_class(L"Windows.Media.SystemMediaTransportControls", &id_interop, (void **)&i);
    if (SUCCEEDED(hr)) hr = i->v->GetForWindow(i, bn_window(), &id_controls, (void **)&controls);
    DROP(i);
    if (FAILED(hr)) { controls = NULL; return hr; }
    of_window = bn_window();
    Object *h = rt_handler(&id_on_pressed, pressed, nothing, NULL);
    controls->v->add_ButtonPressed(controls, h, &token);
    DROP(h);
    return S_OK;
}

void media_stop(void) {
    Updater *u = NULL;
    if (!controls) return;
    controls->v->remove_ButtonPressed(controls, token);
    if (SUCCEEDED(controls->v->get_DisplayUpdater(controls, (Object **)(void *)&u))) {
        u->v->ClearAll(u);
        u->v->Update(u);
    }
    DROP(u);
    controls->v->put_PlaybackStatus(controls, 0);
    controls->v->put_IsPlayEnabled(controls, FALSE);
    controls->v->put_IsPauseEnabled(controls, FALSE);
    controls->v->put_IsStopEnabled(controls, FALSE);
    controls->v->put_IsEnabled(controls, FALSE);
    DROP(controls);
}

static HRESULT describe(const WCHAR *title, const WCHAR *artist, const WCHAR *album) {
    Updater *u = NULL;
    Music *m = NULL;
    Music2 *m2 = NULL;
    HRESULT hr = controls->v->get_DisplayUpdater(controls, (Object **)(void *)&u);
    if (FAILED(hr)) return hr;
    if (!title) hr = u->v->ClearAll(u);
    else {
        void *t = rt_text(title), *a = rt_text(artist), *b = rt_text(album);
        hr = u->v->put_Type(u, 1 /* music */);
        if (SUCCEEDED(hr)) hr = u->v->get_MusicProperties(u, (Object **)(void *)&m);
        if (SUCCEEDED(hr)) {
            m->v->put_Title(m, t);
            m->v->put_Artist(m, a);
            if (SUCCEEDED(m->v->unknown.QueryInterface((Object *)(void *)m, &id_music2, (void **)&m2))) m2->v->put_AlbumTitle(m2, b);
        }
        rt_drop(t), rt_drop(a), rt_drop(b);
    }
    if (SUCCEEDED(hr)) hr = u->v->Update(u);
    DROP(m2);
    DROP(m);
    DROP(u);
    return hr;
}

void media_ask(const char *tag, In *in) {
    static const int status[] = {2, 3, 4}; /* stopped, playing, paused */
    WCHAR *title = in_u8(in) ? in_wide(in) : NULL, *artist = title && in_u8(in) ? in_wide(in) : NULL, *album = title && in_u8(in) ? in_wide(in) : NULL;
    uint8_t now = in_u8(in), can = in_u8(in);
    HRESULT hr = S_OK;
    if (!title && !now && !can) media_stop();
    else if (!bn_window()) hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    else {
        hr = attach();
        if (SUCCEEDED(hr)) {
            InterlockedExchange(&offered, can);
            controls->v->put_IsEnabled(controls, TRUE);
            controls->v->put_IsPlayEnabled(controls, (can & CAN_PLAY) != 0);
            controls->v->put_IsPauseEnabled(controls, (can & CAN_PAUSE) != 0);
            controls->v->put_IsStopEnabled(controls, (can & CAN_STOP) != 0);
            controls->v->put_PlaybackStatus(controls, now < 3 && (now || title) ? status[now] : 0);
            hr = describe(title, artist ? artist : L"", album ? album : L"");
        }
    }
    if (SUCCEEDED(hr)) done(tag);
    else if (hr == REGDB_E_CLASSNOTREG || hr == E_NOTIMPL) failed(tag, BN_NO_UNAVAILABLE, "this Windows has no player for apps");
    else failed_with(tag, hr);
    free(title), free(artist), free(album);
}
