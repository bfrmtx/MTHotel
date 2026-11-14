#include "ediplotter.h"
#include "qcustomplot.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QMimeData>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <numeric>

namespace {
void require(const bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void near(const double actual, const double expected) {
  require(std::isfinite(actual) && std::abs(actual - expected) <= 1e-10 * std::max(1.0, std::abs(expected)),
          "plotted value differs from MTStation data");
}

template <typename T>
T *control(EdiPlotter &window, const char *name) {
  auto *result = window.findChild<T *>(name);
  require(result != nullptr, "missing EDI plotter control");
  return result;
}

QCPGraph *graph(EdiPlotter &window, const size_t stationIndex, const MTCurve curve) {
  for (auto *plot : window.findChildren<QCustomPlot *>())
    for (int i = 0; i < plot->graphCount(); ++i) {
      auto *candidate = plot->graph(i);
      if (candidate->property("stationIndex").toULongLong() == stationIndex &&
          candidate->property("curve").toInt() == static_cast<int>(curve))
        return candidate;
    }
  return nullptr;
}

void checkPlots(EdiPlotter &window) {
  const std::array curves = {
      MTCurve::rhoa_xx, MTCurve::rhoa_xy, MTCurve::rhoa_yx, MTCurve::rhoa_yy,
      MTCurve::phi_xx, MTCurve::phi_xy, MTCurve::phi_yx, MTCurve::phi_yy,
      MTCurve::tx_ampl, MTCurve::tx_phase, MTCurve::ty_ampl, MTCurve::ty_phase,
      MTCurve::coherence_exhy, MTCurve::coherence_eyhx, MTCurve::skew, MTCurve::skew_strike, MTCurve::anisotropy};
  for (size_t s = 0; s < window.stations().size(); ++s) {
    for (const auto curve : curves) {
      const auto data = window.stations()[s].plot_data(curve);
      auto *series = graph(window, s, curve);
      std::vector<size_t> order(data.f.size());
      std::iota(order.begin(), order.end(), 0);
      const bool rho = curve == MTCurve::rhoa_xx || curve == MTCurve::rhoa_xy ||
                       curve == MTCurve::rhoa_yx || curve == MTCurve::rhoa_yy;
      std::erase_if(order, [&](const size_t i) { return rho && data.value[i] <= 0; });
      std::stable_sort(order.begin(), order.end(), [&](const size_t a, const size_t b) { return data.f[a] < data.f[b]; });
      if (order.empty()) {
        require(series == nullptr, "empty curve fabricated a graph");
        continue;
      }
      require(series && static_cast<size_t>(series->dataCount()) == order.size(), "graph lost independent curve samples");
      require(series->lineStyle() == QCPGraph::lsNone, "graph joins across omitted frequencies");
      QCPErrorBars *bars = nullptr;
      for (auto *candidate : series->parentPlot()->findChildren<QCPErrorBars *>())
        if (candidate->dataPlottable() == series)
          bars = candidate;
      require(bars && static_cast<size_t>(bars->data()->size()) == order.size(), "error bars lost sample alignment");
      if (curve == MTCurve::rhoa_xy || curve == MTCurve::rhoa_xx ||
          curve == MTCurve::phi_xy || curve == MTCurve::phi_xx)
        require(series->pen().color() == QColor(Qt::red) && bars->pen().color() == QColor(Qt::red),
                "XY/XX points and error bars must be red for every station");
      if (curve == MTCurve::rhoa_yx || curve == MTCurve::rhoa_yy ||
          curve == MTCurve::phi_yx || curve == MTCurve::phi_yy)
        require(series->pen().color() == QColor(Qt::blue) && bars->pen().color() == QColor(Qt::blue),
                "YX/YY points and error bars must be blue for every station");
      auto point = series->data()->constBegin();
      for (size_t i = 0; i < order.size(); ++i, ++point) {
        near(point->key, data.f[order[i]]);
        near(point->value, data.value[order[i]]);
        near(bars->data()->at(static_cast<qsizetype>(i)).errorPlus, data.error[order[i]]);
        near(bars->data()->at(static_cast<qsizetype>(i)).errorMinus, data.error[order[i]]);
      }
    }
  }
}

void drop(EdiPlotter &window, const QList<QUrl> &urls, const bool accepted) {
  QMimeData mime;
  mime.setUrls(urls);
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
  QDragEnterEvent enter(QPointF(100, 100), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
#else
  QDragEnterEvent enter(QPoint(100, 100), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
#endif
  QApplication::sendEvent(&window, &enter);
  require(enter.isAccepted() == accepted, "drag acceptance is incorrect");
  if (accepted) {
    QDropEvent event(QPointF(100, 100), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &event);
    require(event.isAccepted(), "EDI drop was not accepted");
  }
}

void test_viewer(const QString &screenshotDirectory) {
  EdiPlotter window;
  auto *tabs = control<QTabWidget>(window, "plotTabs");
  auto *tree = control<QTreeWidget>(window, "stationTree");
  const QStringList titles = {"XY - YX", "XX - YY", "Coh", "Tipper", "Anisotropy", "Strike", "rho* - z*"};
  require(tabs->count() == titles.size(), "legacy tab skeleton changed");
  for (int i = 0; i < tabs->count(); ++i)
    require(tabs->tabText(i) == titles[i], "legacy tab title/order changed");
  require(!control<QPushButton>(window, "addMode")->isEnabled(), "unsupported merge control is enabled");
  window.show();
  QApplication::processEvents();
  const QDir data(QString::fromUtf8(EDI_TEST_DATA_DIR));
  const auto saricam = data.filePath(QString::fromUtf8("Sar\xc4\xb1\xc3\xa7"
                                                       "am.edi"));
  const auto brh = data.filePath("brh.edi");
  drop(window, {QUrl("https://example.invalid/test.edi")}, false);
  drop(window, {QUrl::fromLocalFile(saricam), QUrl::fromLocalFile(brh)}, true);
  require(window.stations().size() == 2 && tree->topLevelItemCount() == 2, "multi-file drop did not create two stations");
  require(window.stations()[0].size() == 47 && window.stations()[1].size() == 53,
          "sample reading or SPECTRASECT skipping failed");
  checkPlots(window);
  require(control<QCustomPlot>(window, "xyyxRho")->graphCount() == 4 &&
              control<QCustomPlot>(window, "xyyxPhase")->graphCount() == 4,
          "station overlays are missing from the tensor tab");
  require(graph(window, 0, MTCurve::phi_yx)->parentPlot() == control<QCustomPlot>(window, "xyyxPhase") &&
              graph(window, 0, MTCurve::rhoa_xx)->parentPlot() == control<QCustomPlot>(window, "xxyyRho"),
          "tensor components mapped to wrong tabs");
  require(graph(window, 0, MTCurve::tx_phase)->valueAxis() == control<QCustomPlot>(window, "tipperPlot")->yAxis2 &&
              graph(window, 0, MTCurve::skew_strike)->valueAxis() == control<QCustomPlot>(window, "strikePlot")->yAxis2,
          "secondary axes are not used for tipper phase/strike");
  require(control<QCustomPlot>(window, "xyyxRho")->yAxis->scaleType() == QCPAxis::stLogarithmic &&
              control<QCustomPlot>(window, "xyyxPhase")->yAxis->scaleType() == QCPAxis::stLinear,
          "incorrect resistivity/phase scales");
  window.loadFiles({saricam});
  require(window.stations().size() == 2, "duplicate canonical file path created a station");
  tree->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
  require(!graph(window, 0, MTCurve::rhoa_xy)->visible() && graph(window, 1, MTCurve::rhoa_xy)->visible(),
          "station visibility affected the wrong overlay");
  control<QPushButton>(window, "errorBars")->setChecked(false);
  for (auto *bars : window.findChildren<QCPErrorBars *>())
    require(!bars->visible(), "error-bar toggle did not hide errors");
  tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
  control<QPushButton>(window, "errorBars")->setChecked(true);
  control<QPushButton>(window, "rhoRange3")->click();
  near(control<QCustomPlot>(window, "xyyxRho")->yAxis->range().lower, 1);
  near(control<QCustomPlot>(window, "xxyyRho")->yAxis->range().upper, 100);
  control<QCustomPlot>(window, "tipperPlot")->xAxis->setRange(0.1, 10);
  for (auto *plot : window.findChildren<QCustomPlot *>()) {
    near(plot->xAxis->range().lower, 0.1);
    near(plot->xAxis->range().upper, 10);
  }
  control<QPushButton>(window, "fitAll")->click();
  for (auto *plot : window.findChildren<QCustomPlot *>()) {
    require(plot->xAxis->rangeReversed(), "frequency direction was lost after fitting");
    require(plot->xAxis->coordToPixel(10) < plot->xAxis->coordToPixel(0.1),
            "high frequencies are not displayed to the left of low frequencies");
  }
  for (int i = 0; i < tabs->count(); ++i) {
    tabs->setCurrentIndex(i);
    QApplication::processEvents();
    const auto image = window.grab();
    require(!image.isNull(), "plotter did not render");
    if (!screenshotDirectory.isEmpty())
      require(image.save(QDir(screenshotDirectory).filePath(QString("ediplotter-%1.png").arg(i))), "could not save plotter screenshot");
  }

  QTemporaryDir directory;
  require(directory.isValid(), "could not create EDI GUI fixtures");
  const auto malformed = directory.filePath("malformed.edi");
  QFile invalid(malformed);
  require(invalid.open(QIODevice::WriteOnly) && invalid.write("not an EDI file") > 0, "could not write invalid EDI fixture");
  invalid.close();
  control<QPushButton>(window, "replaceMode")->click();
  window.loadFiles({malformed});
  require(window.stations().size() == 2 && window.statusBar()->currentMessage().contains("failed"),
          "failed replace destroyed stations or failed silently");
  window.loadFiles({brh, brh});
  require(window.stations().size() == 1 && window.stations()[0].size() == 53, "replace did not replace the batch once");
  control<QPushButton>(window, "overlayMode")->click();
  const auto sameName = directory.filePath("brh.edi");
  require(QFile::copy(brh, sameName), "could not create same-basename fixture");
  window.loadFiles({sameName, malformed});
  require(window.stations().size() == 2, "same basename from another directory collided or failed import destroyed data");
  tree->topLevelItem(0)->setSelected(true);
  control<QPushButton>(window, "removeStations")->click();
  require(window.stations().size() == 1 && tree->topLevelItemCount() == 1, "remove selected did not update station storage");
  checkPlots(window);
  control<QPushButton>(window, "clearStations")->click();
  require(window.stations().empty(), "clear did not remove station data");
  for (auto *plot : window.findChildren<QCustomPlot *>())
    require(plot->plottableCount() == 0, "clear left graphs/error bars behind");

  const auto sparse = directory.filePath("sparse.EDI");
  QFile fixture(sparse);
  require(fixture.open(QIODevice::WriteOnly), "could not write sparse EDI fixture");
  const QByteArray text =
      ">HEAD\n>=DEFINEMEAS\n>=MTSECT\nNFREQ=3\n>FREQ //3\n10 1 5\n"
      ">ZXXR //3\n0 2 3\n>ZXXI //3\n0 3 4\n"
      ">ZXYR //3\n1 2 3\n>ZXYI //3\n2 3 4\n>ZXY.VAR //3\n1 4 9\n"
      ">ZYXR //3\n-1 -2 -3\n>ZYXI //3\n-2 -3 -4\n"
      ">ZYYR //3\n1 2 3\n>ZYYI //3\n2 3 4\n"
      ">TXR.EXP //3\n0.1 1e32 0.3\n>TXI.EXP //3\n0.2 0.2 0.4\n>TXVAR.EXP //3\n1 4 9\n>END\n";
  require(fixture.write(text) == text.size(), "could not finish sparse fixture");
  fixture.close();
  drop(window, {QUrl::fromLocalFile(sparse)}, true);
  require(window.stations().size() == 1 && window.stations()[0].size() == 3, "sparse uppercase EDI input failed");
  checkPlots(window);
  require(graph(window, 0, MTCurve::tx_ampl)->dataCount() == 2 &&
              graph(window, 0, MTCurve::rhoa_xx)->dataCount() == 2 &&
              graph(window, 0, MTCurve::rhoa_xy)->dataCount() == 3 &&
              graph(window, 0, MTCurve::ty_ampl) == nullptr,
          "curve-specific missing/logarithmic filtering changed other curves");
  require(window.stations()[0].getResponse(0)->Z(0, 0) == std::complex<double>(0, 0),
          "plot filtering edited the original station");
}
} // namespace

int main(int argc, char *argv[]) {
  QApplication application(argc, argv);
  try {
    test_viewer(argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString{});
    std::cout << "EDI plotter tests passed\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
