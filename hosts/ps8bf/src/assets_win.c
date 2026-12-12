/* SPDX-License-Identifier: GPL-3.0-or-later */
/* assets_win.c — sf_asset_lookup() backed by Win32 RCDATA resources.
 *
 * The GPU resource provider resolves embedded resources through
 * sf_asset_lookup(), which here walks the generated resource table and
 * returns the locked resource bytes. Read-only, zero heap.
 */
#include <windows.h>
#include <string.h>

#include "assets.h"
#include "gpu_asset_ids.h"

static HINSTANCE g_hinst = NULL;

void sf_asset_set_hinstance(HINSTANCE hinst) { g_hinst = hinst; }

/* On Windows the resource tables are the source of truth, so the public
 * table is empty. Consumers only ever call sf_asset_lookup(). */
const sf_asset_t sf_assets[1] = { { NULL, NULL, 0 } };
const int sf_assets_n = 0;

const unsigned char *sf_asset_lookup(const char *path, size_t *len)
{
  int i;
  if(len) *len = 0;
  if(!g_hinst || !path) return NULL;

  /* The Vulkan renderer's embedded resources (SF_GPU_ASSET_RES, ids 4000+).
   * The data pack's table (SF_ASSET_RES, ids 3000+) is retired with the CPU
   * render path (item 16, step B2); the GPU table is the only one left. */
  for(i = 0; i < SF_GPU_ASSET_RES_N; i++)
  {
    const sf_asset_res_t *e = &SF_GPU_ASSET_RES[i];
    if(strcmp(path, e->path) == 0)
    {
      HRSRC hr = FindResourceA(g_hinst, MAKEINTRESOURCEA(e->id),
                               RT_RCDATA);
      HGLOBAL hg;
      void *p;
      DWORD sz;
      if(!hr) return NULL;
      hg = LoadResource(g_hinst, hr);
      if(!hg) return NULL;
      p = LockResource(hg);
      if(!p) return NULL;
      sz = SizeofResource(g_hinst, hr);
      if(len) *len = (size_t)sz;
      return (const unsigned char *)p;
    }
  }
  return NULL;
}