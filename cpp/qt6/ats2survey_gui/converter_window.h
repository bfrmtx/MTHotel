#ifndef CONVERTER_WINDOW_H
#define CONVERTER_WINDOW_H

#include <QMainWindow>
#include <QProcess>
#include <QStringConverter>

class QCloseEvent;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;

class ConverterWindow : public QMainWindow {
public:
  explicit ConverterWindow(QWidget *parent = nullptr);

protected:
  void closeEvent(QCloseEvent *event) override;

private:
  void startConversion();
  void appendOutput();
  void setRunning(bool running);

  QLineEdit *input_;
  QLineEdit *output_;
  QRadioButton *survey_;
  QSpinBox *startRun_;
  QPushButton *start_;
  QPlainTextEdit *log_;
  QWidget *settings_;
  QProcess process_;
  QStringDecoder decoder_{QStringDecoder::Utf8};
};

#endif
