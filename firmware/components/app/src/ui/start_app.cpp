// start_app, stop_app: the one running controller.
#include <memory>

#include "app/app.h"
#include "app_controller.h"

namespace app {
namespace {

std::unique_ptr<ui::AppController> running;

}  // namespace

void start_app(const AppPorts& ports) {
  stop_app();
  running = std::make_unique<ui::AppController>(ports);
  running->start();
}

void stop_app() { running.reset(); }

}  // namespace app
