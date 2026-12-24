/* What win32_access.c and win32_range.c share: UI Automation, loaded when the program runs, because
 * not every toolchain has a library for it. */
#ifndef BLOOD_NATIVE_WIN32_ACCESS_H
#define BLOOD_NATIVE_WIN32_ACCESS_H

#include "win32_host.h"
#include <oleauto.h>
/* In C the header would define its constants in every file that includes it. */
#ifndef __UIA_OtherConstants_MODULE_DEFINED__
#define __UIA_OtherConstants_MODULE_DEFINED__
#endif
#include <uiautomationcore.h>

#define BN_E_NOT_ENABLED ((HRESULT)0x80040200)
#define BN_E_NOT_AVAILABLE ((HRESULT)0x80040201)
#define BN_E_NOT_SUPPORTED ((HRESULT)0x80040204)

typedef struct {
    LRESULT (WINAPI *answer)(HWND window, WPARAM w, LPARAM l, IRawElementProviderSimple *p);
    HRESULT (WINAPI *host)(HWND window, IRawElementProviderSimple **out);
    HRESULT (WINAPI *raise)(IRawElementProviderSimple *p, EVENTID event);
    HRESULT (WINAPI *changed)(IRawElementProviderSimple *p, PROPERTYID property, VARIANT was, VARIANT is);
    HRESULT (WINAPI *structure)(IRawElementProviderSimple *p, enum StructureChangeType what, int *id, int len);
    BOOL (WINAPI *listening)(void);
    HRESULT (WINAPI *disconnect)(IRawElementProviderSimple *p); /* NULL before Windows 8 */
    HRESULT (WINAPI *unsupported)(IUnknown **out);
    HRESULT (WINAPI *notify)(IRawElementProviderSimple *p, int kind, int how, BSTR text, BSTR of); /* NULL before Windows 10 version 1709 */
} BnUia;
extern BnUia bn_uia;

/* The view of an element, or NULL once it has gone. */
BnView *bn_element_view(BnProvider *p);
void bn_element_hold(BnProvider *p);
void bn_element_drop(BnProvider *p);
IRawElementProviderSimple *bn_element_simple(BnProvider *p); /* counted for the caller */

/* win32_range.c: the text of a field, for screen readers that follow the cursor. */
ITextProvider *bn_text_provider(BnProvider *of);

#endif
