# The app's translations, compiled by lrelease and built into its resources as
# :/i18n/pbookorbit_<language>.qm. English has one only for its plurals. To add a language,
# add its file here and to the lupdate command in docs/translating.md.
TRANSLATIONS += \
    $$PWD/../translations/pbookorbit_de.ts \
    $$PWD/../translations/pbookorbit_en.ts
CONFIG += lrelease embed_translations
