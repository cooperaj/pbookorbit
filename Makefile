# Builds PBookOrbit with pocketbook-kit: the kit/ submodule if present, otherwise pb from
# your PATH. PB_KIT=/path/to/pocketbook-kit uses another checkout.
PB_KIT ?= kit
PB := $(if $(wildcard $(PB_KIT)/pb.sh),$(PB_KIT)/pb.sh,pb)

.PHONY: setup run run-offline fake-server run-fake pc arm release test test-map drive translations shell clean icons

# Fetch the kit, its SDK and the container image
setup:
	git submodule update --init --recursive
	$(PB) setup

# Build for PC and open the app in the emulator
run:
	$(PB) run .

# Same, acting as though there were no network (see docs/SIGNING_IN_AND_OFFLINE.md)
run-offline:
	PB_ENV="PBOOKORBIT_OFFLINE=1 $(PB_ENV)" $(PB) run .

# The app against a fake BookOrbit server, so nothing touches a real one. make fake-server
# starts the server in one terminal, then make run-fake opens the app, signed in to it, in
# another. Both build in build/fake, so the emulator there has its own settings, covers and
# downloads. ROUTES picks the server's responses (see tests/drive/fakeserver.sh).
FAKE := PB_BUILD_DIR=build/fake PB_NETWORK=pbookorbit-fake
# exec makes the script the container's first process, the one Ctrl-C goes to
fake-server:
	echo "ROUTES=$(ROUTES) exec bash /src/tests/drive/fakeserver.sh" | $(FAKE) PB_NETWORK_ALIAS=fakeserver $(PB) shell .

run-fake:
	$(FAKE) PB_ENV="PBOOKORBIT_DB=/out/fake/test.db $(PB_ENV)" $(PB) run .

# Build for PC only
pc:
	$(PB) pc .

# Build for the device; copy build/pbookorbit/<sdk>/arm/pbookorbit.app to its applications/
# folder
arm:
	$(PB) arm .

# The SDKs a release has a file for. RK3566 is the InkPad One (PB1030, firmware 6.11) and the
# Verta and Verta Color (6.12).
RELEASE_SDKS ?= B288-6.10 B288-6.11 B300-6.10 RK3566-6.11 RK3566-6.12

# A release's files, a zip per SDK in build/release: see scripts/release.sh.
# SERVER=books.example.com prefills the sign-in server, for builds handed to users of that
# server. Needs python3.
release:
	PB=$(PB) SERVER=$(SERVER) scripts/release.sh $(RELEASE_SDKS)

# Build and run the tests in tests/; see docs/TESTS.md
test:
	@case "$$SUITE" in *[!a-z0-9]*) echo "Invalid test suite" >&2; exit 2;; esac
	PB_QMAKE_ARGS="$$PB_QMAKE_ARGS TEST_SUITE=$$SUITE" $(PB) test .

# Screenshots of the app against a fake server, in tests/drive/out (see docs/TESTS.md).
# DRIVE_ARGS names the screens to take; all of them by default.
DRIVE ?= tests/drive/editions.sh
drive:
	$(PB) drive . $(DRIVE) $(DRIVE_ARGS)

# What the tests cover, as Markdown: each file's tests' names as sentences. Needs python3.
test-map:
	@python3 tests/map.py

# Update the translations in src/i18n from the source, in the build container (see
# docs/LANGUAGES.md). LANGUAGE=de starts German's file.
translations:
	echo "/src/scripts/translations.sh $(LANGUAGE)" | $(PB) shell .

# Render the icons built into the app (src/icons/*.bmp) from their SVG sources
# Needs rsvg-convert and ImageMagick.
icons:
	for svg in src/icons/pbookorbit*.svg; do \
		rsvg-convert "$$svg" | magick - -colorspace Gray -type Palette -depth 8 -compress None "BMP3:$${svg%.svg}.bmp" || exit 1; \
	done
	rsvg-convert src/icons/library.svg | magick - -background white -flatten -colorspace Gray -type Palette -depth 8 -compress None "BMP3:src/icons/library.bmp"
	rsvg-convert -w 37 -h 37 src/icons/offline.svg | magick - -background white -flatten -type TrueColor "BMP3:src/icons/offline.bmp"

# Shell in the build container
shell:
	$(PB) shell .

clean:
	$(PB) clean .
