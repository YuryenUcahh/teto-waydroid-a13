# Convenience wrapper around tools/. Run `make` to build both host libraries.

OUT ?= build
CXX_SRC := src/nbpoke-a13.c
VK_SRC  := src/vkstub-a13.c

.PHONY: all shim vkstub check clean

all: shim vkstub

shim: $(OUT)/libberberis_arm64.so

vkstub: $(OUT)/libvk2.so

$(OUT)/libberberis_arm64.so: $(CXX_SRC) tools/build-shim.sh
	tools/build-shim.sh $(OUT)

$(OUT)/libvk2.so: $(VK_SRC) tools/build-vkstub.sh
	tools/build-vkstub.sh $(OUT)

check: all
	@readelf -d $(OUT)/libberberis_arm64.so | grep -q 'NEEDED.*liblog\.so'
	@readelf --dyn-syms -W $(OUT)/libberberis_arm64.so | grep -q NativeBridgeItf
	@readelf --dyn-syms -W $(OUT)/libvk2.so | grep -q vkMapMemory2
	@echo "check: OK"

clean:
	rm -rf $(OUT)
