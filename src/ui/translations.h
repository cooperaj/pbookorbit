#pragma once

#include <QString>

namespace translations {

// Shows the app in a language: the device's, as inkview's currentLang() gives it ("de",
// "en", "pt_BR"), if the app has a translation for it, else English. Also makes it the
// default locale, which QML's Qt.locale() and number formatting follow. Replaces the
// language used before. Returns the language used, "de" or "en".
QString use(const QString &language);

}
