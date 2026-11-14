#include "converter_window.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTextCursor>
#include <QUrl>
#include <QVBoxLayout>

#include <limits>

namespace {
class DirectoryEdit : public QLineEdit {
public:
  explicit DirectoryEdit(QWidget *parent = nullptr) : QLineEdit(parent) {
    setAcceptDrops(true);
  }

protected:
  void dragEnterEvent(QDragEnterEvent *event) override {
    if (directoryFromDrop(event->mimeData()).isEmpty()) {
      event->ignore();
    } else {
      event->acceptProposedAction();
    }
  }

  void dropEvent(QDropEvent *event) override {
    const QString directory = directoryFromDrop(event->mimeData());
    if (!directory.isEmpty()) {
      setText(QDir::toNativeSeparators(directory));
      event->acceptProposedAction();
    } else {
      event->ignore();
    }
  }

private:
  static QString directoryFromDrop(const QMimeData *data) {
    const auto urls = data->urls();
    if (urls.size() != 1 || !urls.front().isLocalFile()) {
      return {};
    }
    const QString path = urls.front().toLocalFile();
    return QFileInfo(path).isDir() ? path : QString();
  }
};

QWidget *directoryRow(QLineEdit *edit, QWidget *parent) {
  auto *row = new QWidget(parent);
  auto *layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  auto *browse = new QPushButton(QObject::tr("Browse..."), row);
  layout->addWidget(edit);
  layout->addWidget(browse);
  QObject::connect(browse, &QPushButton::clicked, row, [edit, parent]() {
    const QString path = QFileDialog::getExistingDirectory(parent, QObject::tr("Select directory"), edit->text());
    if (!path.isEmpty()) {
      edit->setText(QDir::toNativeSeparators(path));
    }
  });
  return row;
}
} // namespace

ConverterWindow::ConverterWindow(QWidget *parent) : QMainWindow(parent), process_(this) {
  setWindowTitle(tr("ATS to survey"));
  resize(760, 550);

  auto *central = new QWidget(this);
  auto *layout = new QVBoxLayout(central);
  settings_ = new QWidget(central);
  auto *form = new QFormLayout(settings_);
  auto *mode = new QWidget(settings_);
  auto *modeLayout = new QHBoxLayout(mode);
  modeLayout->setContentsMargins(0, 0, 0, 0);
  survey_ = new QRadioButton(tr("Is survey"), mode);
  survey_->setObjectName("surveyMode");
  auto *directory = new QRadioButton(tr("Is directory"), mode);
  directory->setObjectName("directoryMode");
  survey_->setChecked(true);
  modeLayout->addWidget(survey_);
  modeLayout->addWidget(directory);
  modeLayout->addStretch();
  form->addRow(tr("Input type:"), mode);

  input_ = new DirectoryEdit(settings_);
  input_->setObjectName("inputDirectory");
  input_->setPlaceholderText(tr("Drop or select the input directory"));
  output_ = new DirectoryEdit(settings_);
  output_->setObjectName("outputDirectory");
  output_->setText(QDir::toNativeSeparators(QDir::home().filePath("ats2atss")));
  form->addRow(tr("Input directory:"), directoryRow(input_, settings_));
  form->addRow(tr("Output directory:"), directoryRow(output_, settings_));

  startRun_ = new QSpinBox(settings_);
  startRun_->setObjectName("startRun");
  startRun_->setRange(0, std::numeric_limits<int>::max() - 1);
  startRun_->setSpecialValueText(tr("Automatic"));
  startRun_->setToolTip(tr("Automatic uses the converter's default: the next available run for a survey, "
                           "or no run subdirectory for a single directory."));
  form->addRow(tr("Start output runs at number:"), startRun_);
  layout->addWidget(settings_);

  start_ = new QPushButton(tr("Convert"), central);
  start_->setObjectName("convertButton");
  layout->addWidget(start_);
  layout->addWidget(new QLabel(tr("Converter output:"), central));
  log_ = new QPlainTextEdit(central);
  log_->setObjectName("converterOutput");
  log_->setReadOnly(true);
  layout->addWidget(log_, 1);
  setCentralWidget(central);

  process_.setProcessChannelMode(QProcess::MergedChannels);
  connect(start_, &QPushButton::clicked, this, &ConverterWindow::startConversion);
  connect(&process_, &QProcess::readyReadStandardOutput, this, &ConverterWindow::appendOutput);
  connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
      log_->appendPlainText(tr("Could not start the converter: %1").arg(process_.errorString()));
      setRunning(false);
    } else if (error != QProcess::Crashed) {
      log_->appendPlainText(tr("Converter process error: %1").arg(process_.errorString()));
    }
  });
  connect(&process_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
    appendOutput();
    if (status == QProcess::CrashExit) {
      log_->appendPlainText(tr("\nConverter process crashed."));
    } else {
      log_->appendPlainText(tr("\nConverter exited with code %1. Review the output for any errors.").arg(exitCode));
    }
    setRunning(false);
  });
}

void ConverterWindow::startConversion() {
  const QString inputText = input_->text();
  const QString outputText = output_->text();
  if (inputText.isEmpty() || !QFileInfo(inputText).isDir()) {
    QMessageBox::warning(this, tr("Invalid input"), tr("Choose an existing input directory."));
    return;
  }
  if (outputText.isEmpty() || (QFileInfo::exists(outputText) && !QFileInfo(outputText).isDir())) {
    QMessageBox::warning(this, tr("Invalid output"), tr("Choose an output directory or a path to create."));
    return;
  }

  const QString input = QDir::cleanPath(QFileInfo(inputText).absoluteFilePath());
  const QString output = QDir::cleanPath(QFileInfo(outputText).absoluteFilePath());
  QStringList args{survey_->isChecked() ? "-s" : "-i", input,
                   survey_->isChecked() ? "-u" : "-o", output};
  if (startRun_->value() > 0) {
    args << "-r" << QString::number(startRun_->value());
  }

  QDir executableDir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
  if (executableDir.dirName() == "MacOS") {
    executableDir.cdUp();
    executableDir.cdUp();
    executableDir.cdUp();
  }
#endif
  const QString executable = executableDir.filePath(
#ifdef Q_OS_WIN
      "ats2survey.exe"
#else
      "ats2survey"
#endif
  );
  log_->clear();
  decoder_ = QStringDecoder(QStringDecoder::Utf8);
  log_->appendPlainText(tr("Starting converter...\n"));
  setRunning(true);
  process_.start(executable, args);
}

void ConverterWindow::appendOutput() {
  const QString text = decoder_(process_.readAllStandardOutput());
  QTextCursor cursor = log_->textCursor();
  cursor.movePosition(QTextCursor::End);
  cursor.insertText(text);
  log_->setTextCursor(cursor);
  log_->ensureCursorVisible();
}

void ConverterWindow::setRunning(bool running) {
  settings_->setEnabled(!running);
  start_->setEnabled(!running);
}

void ConverterWindow::closeEvent(QCloseEvent *event) {
  if (process_.state() != QProcess::NotRunning) {
    if (QMessageBox::question(this, tr("Conversion in progress"),
                              tr("Stop the converter and close? Output may be incomplete."),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
      event->ignore();
      return;
    }
    process_.kill();
    process_.waitForFinished();
  }
  event->accept();
}
