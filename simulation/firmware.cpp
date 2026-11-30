#include <mutex>
#include <queue>

#include ".run/sketch.ino"

int main() {
  std::mutex mutex;
  std::queue<std::string> commands;
  bool running = true;
  std::thread input([&] {
    for (std::string line; std::getline(std::cin, line);) {
      std::lock_guard guard(mutex);
      commands.push(std::move(line));
    }
    std::lock_guard guard(mutex);
    running = false;
  });

  setup();
  while (true) {
    std::queue<std::string> pending;
    {
      std::lock_guard guard(mutex);
      if (!running) break;
      commands.swap(pending);
    }
    while (!pending.empty()) {
      const std::string command = std::move(pending.front());
      pending.pop();
      if (command.starts_with("feed\t")) {
        mqtt.receive(TOPIC_CMD, command.substr(5));
      } else if (command.starts_with("distance\t")) {
        sensorDistance = std::stod(command.substr(9));
      } else if (command == "next" && trangThaiCua == CUA_DONG && !canGuiMucSom) {
        const auto elapsed = millis() - lanGuiMucCuoiMs;
        if (elapsed < CHU_KY_GUI_MS) clockOffset += CHU_KY_GUI_MS - elapsed;
      } else if (command == "online" || command == "offline") {
        brokerConnected = command == "online";
      }
    }
    loop();
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
  input.join();
}
