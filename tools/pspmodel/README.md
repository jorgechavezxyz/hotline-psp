# PSP model
`mx.cpp` runs the real PSP program on the Mac, instruction by instruction, with the PSP's two 16 KB caches (within about 10% of one real run). PPSSPP does not model the caches.

    tools/pspmodel/run.sh LABEL chapters/c8 clear/c7 metro     # results: build/run/model/LABEL
    python3 tools/pspmodel/compare.py OLD NEW                  # times per room, in ms
    python3 tools/pspmodel/functions.py 1 30 build/run/model/LABEL/chapters_c8     # costliest functions; 0 = logic, 1 = drawing

`tools/hot.txt` is the order in which the linker places the busiest functions, so that they do not push each other out of the instruction cache. After larger code changes make it again: `build_psp.sh`, `run.sh p metro chapters/c2 chapters/c5 chapters/c8 chapters/c11 clear/c14 clear/c7 chapters/c17`, `../class09-psp/.venv/bin/python tools/pspmodel/order.py p`, `build_psp.sh`. A name that no longer exists is ignored.
