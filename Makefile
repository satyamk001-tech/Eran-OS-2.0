SHELL := /bin/bash
.PHONY: all help dependencies configure kernel bootloader native desktop applications rootfs iso test test-vm run run-uefi clean release

PYTHON ?= /usr/bin/python3
CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O2
NATIVE_SRCS := native/eran_util.c native/eran_calc.c native/eran_sysmon.c native/eran_devmgr.c
TOOLS_PY := $(CURDIR)/build/tools/usr/lib/python3/dist-packages
TOOLS_LIB := $(CURDIR)/build/tools/usr/lib/x86_64-linux-gnu
QT_PLUGINS := /usr/lib/x86_64-linux-gnu/qt5/plugins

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

dependencies:
	mkdir -p build/debs build/tools
	$(PYTHON) scripts/fetch $$(cat system/compact.packages)

configure:
	bash -c 'source kernel/config && echo "Kernel: $$K ($$DEB)"'
	for t in cpio zstd grub-mkrescue xorriso busybox python3; do command -v "$$t" >/dev/null; done

kernel:
	bash -c 'set -e; source kernel/config; pkg=/var/cache/apt/archives/$$DEB; [ -r "$$pkg" ] || pkg=build/debs/$$DEB; [ -f "$$pkg" ] || (cd build/debs && apt-get download "linux-image-$$K"); echo "$$HASH  $$pkg" | sha256sum -c; dpkg-deb -x "$$pkg" build/kernel'

bootloader:
	test -f boot/grub.cfg && test -f scripts/efi

native:
	$(CC) $(CFLAGS) -fPIC -shared $(NATIVE_SRCS) -lm -o native/liberan_native.so
	$(CC) $(CFLAGS) native/eran_cli.c $(NATIVE_SRCS) -lm -o native/eran-sys

desktop:
	$(PYTHON) -m py_compile desktop/eran.py desktop/files.py

applications: native
	$(PYTHON) -m py_compile desktop/files.py $$(find applications -name '*.py' 2>/dev/null)

rootfs: iso

iso:
	bash build-eran.sh

test: native
	$(PYTHON) tests/test_guards.py
	PYTHONPATH="$(TOOLS_PY)" LD_LIBRARY_PATH="$(TOOLS_LIB)" QT_QPA_PLATFORM_PLUGIN_PATH="$(QT_PLUGINS)" $(PYTHON) test.py
	PYTHONPATH="$(TOOLS_PY)" LD_LIBRARY_PATH="$(TOOLS_LIB)" QT_QPA_PLATFORM_PLUGIN_PATH="$(QT_PLUGINS)" $(PYTHON) tests/test_apps.py

test-vm:
	$(PYTHON) tests/verify_vm.py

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
	$(PYTHON) tests/ui_vm.py

test-vm-offline:
	$(PYTHON) -u tests/verify_vm.py --offline

.PHONY: check-source
check-source:
	for f in build.sh build-eran.sh scripts/desktop scripts/stage-full-apps scripts/module-index scripts/trixie-{root,configure,live,plan,prepare,pack,iso} tests/vm; do bash -n "$$f" || exit; done
	for f in initramfs/init* system/start-ede system/eran-session; do sh -n "$$f" || exit; done
	grub-script-check boot/grub.cfg
	grub-script-check boot/trixie.cfg
	grub-script-check boot/trixie-efi.cfg
	$(PYTHON) -m py_compile tests/*.py scripts/fetch scripts/manifest scripts/trixie-fetch
	$(CC) $(CFLAGS) -fsyntax-only applications/eran-installer/eran-install-run.c native/*.c

.PHONY: test-keyboard
test-keyboard:
	$(PYTHON) tests/keyboard_vm.py

.PHONY: debian-plan debian-live
debian-plan:
	scripts/trixie-plan

debian-live:
	scripts/trixie-live
