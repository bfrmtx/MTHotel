#include "converter_window.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include <iostream>

namespace {
bool check(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
  }
  return condition;
}

bool waitForProcess(QProcess *process) {
  QElapsedTimer timer;
  timer.start();
  while (process->state() != QProcess::NotRunning && timer.elapsed() < 30000) {
    QApplication::processEvents();
    QThread::msleep(10);
  }
  QApplication::processEvents();
  return check(process->state() == QProcess::NotRunning, "converter timed out");
}
} // namespace

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QTemporaryDir temporary;
  if (!check(temporary.isValid(), "temporary directory")) {
    return 1;
  }
  const QString stationName = QString::fromUtf8("Sar\xC4\xB1\xC3\xA7" "am");
  const QString inputPath = temporary.filePath("input with spaces " + stationName);
  const QString surveyPath = temporary.filePath("survey " + stationName);
  const QString directoryOutput = temporary.filePath("directory output " + stationName);
  const QString surveyOutput = temporary.filePath("survey output " + stationName);
  if (!check(QDir().mkpath(inputPath) && QDir().mkpath(surveyPath + "/ts/" + stationName), "create input directories")) {
    return 1;
  }

  ConverterWindow window;
  auto *input = window.findChild<QLineEdit *>("inputDirectory");
  auto *output = window.findChild<QLineEdit *>("outputDirectory");
  auto *survey = window.findChild<QRadioButton *>("surveyMode");
  auto *directory = window.findChild<QRadioButton *>("directoryMode");
  auto *run = window.findChild<QSpinBox *>("startRun");
  auto *start = window.findChild<QPushButton *>("convertButton");
  auto *log = window.findChild<QPlainTextEdit *>("converterOutput");
  auto *process = window.findChild<QProcess *>();
  if (!check(input && output && survey && directory && run && start && log && process, "find controls")) {
    return 1;
  }
  if (app.arguments().contains("--check-missing-converter")) {
    input->setText(inputPath);
    output->setText(directoryOutput);
    start->click();
    return waitForProcess(process) &&
                   check(log->toPlainText().contains("Could not start the converter"), "missing converter reported") &&
                   check(start->isEnabled(), "controls restored after start failure")
               ? 0
               : 1;
  }
  if (!check(output->text() == QDir::toNativeSeparators(QDir::home().filePath("ats2atss")), "home output default") ||
      !check(survey->isChecked() && run->value() == 0, "survey and automatic defaults")) {
    return 1;
  }

  QMimeData mime;
  mime.setUrls({QUrl::fromLocalFile(inputPath)});
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
  const QPointF dragPosition(1, 1);
#else
  const QPoint dragPosition(1, 1);
#endif
  QDragEnterEvent enter(dragPosition, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(input, &enter);
  QDropEvent drop(QPointF(1, 1), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(input, &drop);
  if (!check(enter.isAccepted() && drop.isAccepted() && QDir::fromNativeSeparators(input->text()) == inputPath,
             "directory drag and drop")) {
    return 1;
  }
  QFile file(temporary.filePath("not-a-directory"));
  if (!check(file.open(QIODevice::WriteOnly), "create file for drag test")) {
    return 1;
  }
  file.close();
  QMimeData fileMime;
  fileMime.setUrls({QUrl::fromLocalFile(file.fileName())});
  QDragEnterEvent fileEnter(dragPosition, Qt::CopyAction, &fileMime, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(output, &fileEnter);
  if (!check(!fileEnter.isAccepted(), "reject file drop")) {
    return 1;
  }

  directory->setChecked(true);
  output->setText(directoryOutput);
  run->setValue(7);
  start->click();
  if (!check(process->arguments() == QStringList{"-i", inputPath, "-o", directoryOutput, "-r", "7"}, "directory arguments") ||
      !check(!start->isEnabled(), "disable controls while running") || !waitForProcess(process) ||
      !check(process->exitCode() == 0, "directory conversion exit code") ||
      !check(QFileInfo(directoryOutput + "/" + QFileInfo(inputPath).fileName() + "/run_007").isDir(), "directory run output") ||
      !check(log->toPlainText().contains("All conversion tasks finished."), "captured converter output") ||
      !check(start->isEnabled(), "re-enable controls")) {
    return 1;
  }

  run->setValue(0);
  start->click();
  if (!check(process->arguments() == QStringList{"-i", inputPath, "-o", directoryOutput}, "directory automatic arguments") ||
      !waitForProcess(process) || !check(process->exitCode() == 0, "automatic directory conversion exit code")) {
    return 1;
  }

  survey->setChecked(true);
  input->setText(surveyPath);
  output->setText(surveyOutput);
  run->setValue(0);
  start->click();
  if (!check(process->arguments() == QStringList{"-s", surveyPath, "-u", surveyOutput}, "survey automatic arguments") ||
      !waitForProcess(process) || !check(process->exitCode() == 0, "survey conversion exit code") ||
      !check(log->toPlainText().contains("Survey scanned, found 1 stations."), "survey output captured") ||
      !check(QFileInfo(surveyOutput + "/stations/" + stationName).isDir(), "Unicode station output")) {
    return 1;
  }

  input->setText(inputPath);
  run->setValue(12);
  start->click();
  if (!check(process->arguments() == QStringList{"-s", inputPath, "-u", surveyOutput, "-r", "12"}, "survey run arguments") ||
      !waitForProcess(process) || !check(process->exitCode() != 0, "report survey error exit") ||
      !check(log->toPlainText().contains("does not contain 'ts'"), "captured standard error") ||
      !check(log->toPlainText().contains("exited with code 1"), "reported error status")) {
    return 1;
  }
  const QString isolatedTest = temporary.filePath(QFileInfo(app.applicationFilePath()).fileName());
  if (!check(QFile::copy(app.applicationFilePath(), isolatedTest), "copy isolated test executable")) {
    return 1;
  }
  QProcess isolated;
  isolated.start(isolatedTest, {"--check-missing-converter"});
  if (!check(isolated.waitForFinished(30000), "isolated test finished") ||
      !check(isolated.exitStatus() == QProcess::NormalExit && isolated.exitCode() == 0,
             "missing converter test")) {
    std::cerr << isolated.readAllStandardError().constData();
    return 1;
  }
  std::cout << "ats2survey_gui tests passed\n";
  return 0;
}
