#include "translations.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <memory>

namespace translations {

// The app's, then Qt's own, for the texts Qt makes, such as file errors. Qt's are used
// where the device has them.
static std::unique_ptr<QTranslator> appTranslator;
static std::unique_ptr<QTranslator> qtTranslator;

QString use(const QString &language)
{
    for (auto *translator : {&appTranslator, &qtTranslator}) {
        if (*translator)
            QCoreApplication::removeTranslator(translator->get());
        translator->reset();
    }

    // "pt_BR" and "pt-BR" use pt's
    QString used = language.section('_', 0, 0).section('-', 0, 0).toLower();
    auto app = std::make_unique<QTranslator>();
    // English has one too, for its plurals ("1 book", "2 books")
    if (used.isEmpty() || !app->load(":/i18n/pbookorbit_" + used)) {
        used = "en";
        // Built in, so it's there
        (void)app->load(":/i18n/pbookorbit_en");
    }
    QCoreApplication::installTranslator(app.get());
    appTranslator = std::move(app);

    auto qt = std::make_unique<QTranslator>();
    if (used != "en" && qt->load("qtbase_" + used, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(qt.get());
        qtTranslator = std::move(qt);
    }

    QLocale::setDefault(QLocale(used));
    return used;
}

}
