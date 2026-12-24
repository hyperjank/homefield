# HOMEFIELD as a web page: `make` writes site/homefield.wasm and the page,
# `make serve` serves it at http://localhost:8000/ (needs Emscripten).
WEB_SCREEN := 480x320
WEB_NAME := homefield
WEB_OUT_DIR := site
WEB_CONFIG_DIR := ../host
WEB_FLAGS := -DSHAPOGFX3D_SHADER=1
WEB_PAGE := no
include web.mk
