SHELL := /bin/bash
.PHONY: all help dependencies configure kernel bootloader native desktop applications rootfs iso test test-vm run run-uefi clean release

CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O2
NATIVE_SRCS := native/eran_util.c native/eran_calc.c native/eran_sysmon.c native/eran_devmgr.c
UI_SRCS := native/ui/eran_ui.c native/ui/eran_cfg.c native/tools/eran_sha256.c
HAS_STAGED_DEV := $(wildcard build/dev/usr/include)
DEV_INC ?= $(if $(HAS_STAGED_DEV),build/dev/usr/include,/usr/include)
GUI_CFLAGS := -std=c11 -Inative -Inative/ui -Inative/tools \
	-I$(DEV_INC) -I$(DEV_INC)/x86_64-linux-gnu -I$(DEV_INC)/cairo \
	-I$(DEV_INC)/pango-1.0 -I$(DEV_INC)/glib-2.0 -I$(DEV_INC)/../lib/x86_64-linux-gnu/glib-2.0/include \
	-I$(DEV_INC)/harfbuzz -I$(DEV_INC)/freetype2 -I$(DEV_INC)/librsvg-2.0 -I$(DEV_INC)/gdk-pixbuf-2.0
SYSTEM_JPEG ?= -ljpeg
JPEG_LIB ?= -l:libjpeg.so.8
GUI_LIBS ?= $(if $(HAS_STAGED_DEV),\
	-l:libX11.so.6 -l:libcairo.so.2 -l:libpangocairo-1.0.so.0 -l:libpango-1.0.so.0 \
	-l:librsvg-2.so.2 -l:libgobject-2.0.so.0 -l:libglib-2.0.so.0 -l:libpng16.so.16 $(JPEG_LIB) -pthread -lm,\
	-lX11 -lcairo -lpangocairo-1.0 -lpango-1.0 -lrsvg-2 -lgobject-2.0 -lglib-2.0 -lpng16 $(SYSTEM_JPEG) -pthread -lm)
PNG_LIB ?= $(if $(HAS_STAGED_DEV),-l:libpng16.so.16,-lpng16)

all: test iso

help:
	@echo "Eran OS 2.0 (Afterglow) Build Targets:"
	@echo "  make dependencies   Fetch staged userspace .deb dependencies into build/tools"
	@echo "  make configure      Verify host tools and kernel configuration"
	@echo "  make kernel         Extract configured Linux kernel package into build/kernel"
	@echo "  make bootloader     Build GRUB BIOS/UEFI boot configuration"
	@echo "  make desktop        Validate desktop shell and Street Pop assets"
	@echo "  make applications   Validate built-in Eran applications"
	@echo "  make rootfs         Stage rootfs tree (delegates to build-eran.sh)"
	@echo "  make iso            Build dist/Eran-OS-2.0-Afterglow-amd64.iso + sha256"
	@echo "  make test           Run offscreen desktop and application tests"
	@echo "  make test-vm        Run automated QEMU BIOS & UEFI boot verification"
	@echo "  make test-vm-offline  Check installation and persistence without a NIC"
	@echo "  make test-ui          Check mouse, keyboard and app windows in diskless QEMU"
	@echo "  make run            Boot ISO in QEMU (BIOS)"
	@echo "  make run-uefi       Boot ISO in QEMU (UEFI/OVMF)"
	@echo "  make clean          Remove temporary build/out artifacts (keeps build/debs & build/tools)"
	@echo "  make release        Run tests, build ISO, and verify SHA256 checksum"

dependencies: tools
	mkdir -p build/debs build/tools
	./build/bin/eran-fetch $$(cat system/compact.packages)

.PHONY: dev-deps
dev-deps: tools
	mkdir -p build/debs build/dev
	./build/bin/eran-fetch --dest build/dev $$(cat system/dev.packages)

configure:
	bash -c 'source kernel/config && echo "Kernel: $$K ($$DEB)"'
	for t in cpio zstd grub-mkrescue xorriso busybox gcc; do command -v "$$t" >/dev/null; done

kernel:
	bash -c 'set -e; source kernel/config; pkg=/var/cache/apt/archives/$$DEB; [ -r "$$pkg" ] || pkg=build/debs/$$DEB; [ -f "$$pkg" ] || (cd build/debs && apt-get download "linux-image-$$K"); echo "$$HASH  $$pkg" | sha256sum -c; dpkg-deb -x "$$pkg" build/kernel'

bootloader:
	test -f boot/grub.cfg && test -f scripts/efi

native:
	$(CC) -std=c11 $(CFLAGS) -fPIC -shared $(NATIVE_SRCS) -lm -o native/liberan_native.so
	$(CC) -std=c11 $(CFLAGS) native/eran_cli.c $(NATIVE_SRCS) -lm -o native/eran-sys

.PHONY: tools
tools:
	mkdir -p build/bin
	$(CC) -std=c11 $(CFLAGS) native/tools/eran_fetch.c native/tools/eran_sha256.c -pthread -o build/bin/eran-fetch
	$(CC) -std=c11 $(CFLAGS) native/tools/eran_manifest.c native/tools/eran_sha256.c -o build/bin/eran-manifest
	$(CC) -std=c11 $(CFLAGS) native/tools/eran_pack_theme.c native/tools/eran_sha256.c -o build/bin/eran-pack-theme
	$(CC) -std=c11 $(CFLAGS) native/tools/eran_trixie_fetch.c native/tools/eran_sha256.c -pthread -o build/bin/eran-trixie-fetch
	$(CC) -std=c11 $(CFLAGS) native/tools/eran_monitor.c -o build/bin/eran-monitor
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/tools/eran_gallery.c $(UI_SRCS) $(GUI_LIBS) -o build/bin/eran-gallery

desktop:
	mkdir -p build/bin
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/desktop/eran_desktop.c $(UI_SRCS) native/eran_util.c $(GUI_LIBS) -o build/bin/eran-desktop

applications: native
	mkdir -p build/bin
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/files.c $(UI_SRCS) $(NATIVE_SRCS) $(GUI_LIBS) -o build/bin/eran-files
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/calc.c $(UI_SRCS) native/eran_util.c native/eran_calc.c $(GUI_LIBS) -o build/bin/eran-calculator
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/taskmgr.c $(UI_SRCS) $(NATIVE_SRCS) $(GUI_LIBS) -o build/bin/eran-task-manager
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/devmgr.c $(UI_SRCS) native/eran_util.c native/eran_devmgr.c $(GUI_LIBS) -o build/bin/eran-device-manager
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/photos.c $(UI_SRCS) native/eran_util.c $(GUI_LIBS) -o build/bin/eran-photos
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/updater.c $(UI_SRCS) native/eran_util.c $(GUI_LIBS) -o build/bin/eran-updater
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/assistant.c $(UI_SRCS) $(NATIVE_SRCS) $(GUI_LIBS) -o build/bin/eran-ai
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/apps/installer.c $(UI_SRCS) native/eran_util.c $(GUI_LIBS) -o build/bin/eran-installer

rootfs: iso

iso:
	bash build-eran.sh

test: native tools desktop applications
	$(CC) $(CFLAGS) $(GUI_CFLAGS) native/tests/test_c_apps.c $(UI_SRCS) $(NATIVE_SRCS) $(GUI_LIBS) -o build/bin/test_c_apps
	./build/bin/test_c_apps

test-vm:
	mkdir -p build/bin
	$(CC) -std=c11 $(CFLAGS) -Inative -Inative/tools -I$(DEV_INC) native/tests/verify_vm_c.c native/tests/eran_vm.c native/tools/eran_sha256.c $(PNG_LIB) -o build/bin/verify_vm
	./build/bin/verify_vm

run:
	./tests/vm bios

run-uefi:
	./tests/vm uefi

clean:
	rm -rf build/root build/iso build/grub build/kernel build/bootx64.efi build/efi.img build/libs build/*.log build/*.sock build/*.png out native/*.so native/eran-sys

release: test iso
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-amd64.iso.sha256

.PHONY: test-ui test-vm-offline
test-ui:
	mkdir -p build/bin
	$(CC) -std=c11 $(CFLAGS) -Inative -Inative/tools -I$(DEV_INC) native/tests/ui_vm_c.c native/tests/eran_vm.c native/tools/eran_sha256.c $(PNG_LIB) -o build/bin/ui_vm
	./build/bin/ui_vm

test-vm-offline:
	mkdir -p build/bin
	$(CC) -std=c11 $(CFLAGS) -Inative -Inative/tools -I$(DEV_INC) native/tests/verify_vm_c.c native/tests/eran_vm.c native/tools/eran_sha256.c $(PNG_LIB) -o build/bin/verify_vm
	./build/bin/verify_vm --offline

.PHONY: check-source
check-source:
	for f in build.sh build-eran.sh scripts/desktop scripts/stage-full-apps scripts/module-index scripts/trixie-{test-initrd,capability,di,di-fetch,root,configure,live,plan,prepare,pack,iso} tests/vm; do bash -n "$$f" || exit; done
	for f in initramfs/init* system/start-ede system/eran-session scripts/fetch scripts/manifest scripts/trixie-fetch tests/monitor; do sh -n "$$f" || exit; done
	grub-script-check boot/grub.cfg
	grub-script-check boot/trixie.cfg
	grub-script-check boot/trixie-install.cfg
	grub-script-check boot/trixie-efi.cfg
	$(CC) -std=c11 $(CFLAGS) -I$(DEV_INC) -fsyntax-only applications/eran-installer/eran-install-run.c native/*.c native/tools/eran_apt_refresh.c native/tools/eran_fetch.c native/tools/eran_manifest.c native/tools/eran_pack_theme.c native/tools/eran_trixie_fetch.c native/tools/eran_monitor.c native/tools/eran_sha256.c native/tests/eran_vm.c native/tests/verify_vm_c.c native/tests/ui_vm_c.c native/tests/trixie_vm.c native/tests/installer_vm.c native/tests/debian_disk_vm.c
	$(CC) $(CFLAGS) $(GUI_CFLAGS) -fsyntax-only native/ui/*.c native/apps/*.c native/desktop/*.c native/tests/test_c_apps.c native/tools/eran_gallery.c

.PHONY: test-keyboard
test-keyboard: test-ui

.PHONY: debian-plan debian-live
debian-plan:
	scripts/trixie-plan

debian-live:
	scripts/trixie-live

.PHONY: test-trixie
build/bin/trixie_vm: native/tests/trixie_vm.c native/tests/eran_vm.c native/tests/eran_vm.h
	mkdir -p build/bin
	$(CC) -std=c11 $(CFLAGS) -I$(DEV_INC) $(filter %.c,$^) $(PNG_LIB) -o $@

test-trixie: build/bin/trixie_vm
	mkdir -p build/trixie
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-trixie-live-amd64.iso.sha256
	./build/bin/trixie_vm

.PHONY: test-trixie-uefi
test-trixie-uefi:
	mkdir -p build/bin build/trixie/uefi
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-trixie-live-amd64.iso.sha256
	$(CC) -std=c11 $(CFLAGS) -DTRIXIE_UEFI -I$(DEV_INC) native/tests/trixie_vm.c native/tests/eran_vm.c $(PNG_LIB) -o build/bin/trixie_vm_uefi
	cp /usr/share/OVMF/OVMF_VARS_4M.fd build/trixie/uefi/vars.fd
	./build/bin/trixie_vm_uefi

.PHONY: debian-installer probe-installer test-installer-live
debian-installer:
	bash scripts/trixie-di-fetch
	bash scripts/trixie-di

probe-installer:
	mkdir -p build/bin build/trixie/di
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso.sha256
	$(CC) -std=c11 $(CFLAGS) -I$(DEV_INC) native/tests/installer_vm.c native/tests/eran_vm.c $(PNG_LIB) -o build/bin/installer_vm
	./build/bin/installer_vm

test-installer-live:
	mkdir -p build/bin build/trixie/di/live
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso.sha256
	$(CC) -std=c11 $(CFLAGS) -DTRIXIE_COMBINED -I$(DEV_INC) native/tests/trixie_vm.c native/tests/eran_vm.c $(PNG_LIB) -o build/bin/trixie_combined_vm
	./build/bin/trixie_combined_vm

.PHONY: test-capabilities
test-capabilities:
	source scripts/trixie-capability && check_iso_ptp dist/Eran-OS-2.0-Afterglow-trixie-live-amd64.iso && check_iso_ptp dist/Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso

.PHONY: test-installer-live-uefi
test-installer-live-uefi:
	mkdir -p build/bin build/trixie/di/uefi
	cd dist && sha256sum -c Eran-OS-2.0-Afterglow-trixie-installer-amd64.iso.sha256
	$(CC) -std=c11 $(CFLAGS) -DTRIXIE_COMBINED -DTRIXIE_UEFI -I$(DEV_INC) native/tests/trixie_vm.c native/tests/eran_vm.c $(PNG_LIB) -o build/bin/trixie_combined_uefi
	cp /usr/share/OVMF/OVMF_VARS_4M.fd build/trixie/di/uefi/vars.fd
	./build/bin/trixie_combined_uefi

.PHONY: debian-vm-tools test-debian-install
debian-vm-tools:
	mkdir -p build/di-test/tools build/bin
	cd build/di-test && if ! test -x tools/usr/bin/nbdkit; then apt-get download nbdkit && dpkg-deb -x nbdkit_*_amd64.deb tools; fi
	build/di-test/tools/usr/bin/nbdkit build/di-test/tools/usr/lib/x86_64-linux-gnu/nbdkit/plugins/nbdkit-memory-plugin.so --dump-plugin | grep -qx 'zstd=yes'
	$(CC) -std=c11 $(CFLAGS) native/tests/debian_disk_vm.c -o build/bin/debian_disk_vm

test-debian-install: debian-vm-tools
	bash scripts/trixie-test-initrd
	cp /usr/share/OVMF/OVMF_VARS_4M.fd build/di-test/vars.fd
	./build/bin/debian_disk_vm
