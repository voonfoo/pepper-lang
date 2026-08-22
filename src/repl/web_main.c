/* Entry point for the WASM build of the Pepper REPL served by the docs site.
 *
 * All REPL functionality lives in pepper_lib: src/repl/repl.c exposes the
 * web_repl_* API under __EMSCRIPTEN__. This translation unit only anchors
 * the CMake executable target and exports an ABI marker the web front end
 * can use to verify it loaded a compatible module. main() is never invoked:
 * the module is built with -sINVOKE_RUN=0. */

#ifndef __EMSCRIPTEN__
#error "web_main.c is only compiled for Emscripten builds (see root CMakeLists.txt)"
#endif

#include <emscripten.h>

EMSCRIPTEN_KEEPALIVE
int pepper_wasm_abi_version(void) {
    return 1;
}
