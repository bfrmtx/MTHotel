#include "tsplotter.h"

#include <QApplication>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QMimeData>
#include <QTemporaryDir>
#include <QTreeWidgetItem>
#include <QUrl>

#include <cstdlib>
#include <iostream>

namespace {
void require(const bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void check_loaded(tsplotter &window, const QString &json) {
  const auto plots = window.findChildren<tplot *>();
  require(plots.size() == 2, "expected one time-series and one spectral plot");
  require(plots.front()->chan->get_json_filepath() == mstr::path_from_utf8(json.toUtf8().toStdString()),
          "loaded channel path lost Unicode");
}

void drop_directory(tsplotter &window, const QString &path) {
  QMimeData data;
  data.setUrls({QUrl::fromLocalFile(path)});
  QDropEvent event(QPointF(0, 0), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
  window.dropEvent(&event);
}

void test_unicode_paths() {
  QTemporaryDir temporary;
  require(temporary.isValid(), "could not create temporary directory");
  const QString survey = temporary.filePath(QStringLiteral("Survey_\u6d4b"));
  const QString run = survey + QStringLiteral("/stations/Sar\u0131\u00e7am/run_001");
  require(QDir().mkpath(run), "could not create Unicode survey");
  const QString base = run + QStringLiteral("/084_ADU-\u6d4b_C000_TEx_128Hz");
  const QString json = base + ".json";
  const QString atss = base + ".atss";
  const QString sample = QString::fromUtf8(MTHOTEL_TEST_SOURCE_DIR) +
                         QStringLiteral("/cpp/doc/new_survey_structure/Northern_Mining/stations/Sar\u0131\u00e7am/"
                                        "run_001/084_ADU-07e_C000_TEx_128Hz.json");
  require(QFile::copy(sample, json), "could not copy channel JSON");
  QFile data(atss);
  require(data.open(QIODevice::WriteOnly), "could not create time-series data");
  const QByteArray samples(4096 * static_cast<int>(sizeof(double)), '\0');
  require(data.write(samples) == samples.size(), "could not write time-series data");
  data.close();

  {
    tsplotter window;
    window.load_files({json});
    check_loaded(window, json);
  }
  {
    tsplotter window;
    window.load_files({atss});
    check_loaded(window, json);
  }
  {
    tsplotter window;
    drop_directory(window, run);
    check_loaded(window, json);
  }
  {
    tsplotter window;
    drop_directory(window, survey);
    auto *tree = window.findChild<QtSurveyTree *>();
    require(tree && tree->topLevelItemCount() == 1, "Unicode survey did not load");
    auto *station = tree->topLevelItem(0);
    require(station->text(0) == QStringLiteral("Sar\u0131\u00e7am") && station->childCount() == 1 &&
                station->child(0)->childCount() == 1,
            "Unicode survey station or channel was not scanned");
    station->setCheckState(0, Qt::Checked);
    require(QMetaObject::invokeMethod(&window, "load_selected_tree_channels", Qt::DirectConnection),
            "could not load selected tree channel");
    check_loaded(window, json);
  }
}
} // namespace

int main(int argc, char *argv[]) {
  try {
    QApplication application(argc, argv);
    test_unicode_paths();
    std::cout << "tsplotter Unicode path tests passed\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
