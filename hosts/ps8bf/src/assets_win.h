/* SPDX-License-Identifier: GPL-3.0-or-later */
/* assets_win.h — Windows asset store over the DLL's RCDATA resources.
 *
 * The GPU resource provider resolves embedded resources through
 * sf_asset_lookup(), which walks the generated resource table and returns
 * the locked resource bytes. On Windows these ship as RCDATA resources and
 * this module serves them. DllMain passes the module handle in.
 */
#pragma once

#include <windows.h>

/* Record the DLL instance so FindResource can find the embedded resources. */
void sf_asset_set_hinstance(HINSTANCE hinst);