#include "converter_window.h"

#include <QApplication>

int main(int argc, char *argv[]) {
  QApplication application(argc, argv);
  QCoreApplication::setApplicationName("ats2survey_gui");
  ConverterWindow window;
  window.show();
  return application.exec();
}
