TARGET = tst_translator
SOURCES += tst_translator.cpp
include(../../common.pri)
include(../../support/support.pri)
# The app's translations, at :/i18n as in the app
include(../../../src/translations.pri)
# A German translation that replaces one system text, in place of a real one
TRANSLATIONS -= $$absolute_path(../../../src/i18n/pbookorbit_de.ts, $$PWD)
TRANSLATIONS += i18n/pbookorbit_de.ts
