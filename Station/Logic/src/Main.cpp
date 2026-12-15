#include <thread>
#include <vector>

#include "Station.h"
#include "ApplicationLogic.h"
#include "PositioningEngine.h"
#include "AnchorConnectionState.h"
#include "ApStatusEstimate.h"
#include "GuiEngine.h"
#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    ApPositionQueue positionQueue;
    ApStatusQueue statusQueue;
    AnchorConnectionQueue connectionQueue;

    Gui gui(
        positionQueue,
        statusQueue,
        connectionQueue
    );

    gui.setWindowTitle("Station - GUI Test");
    gui.resize(1200, 800);
    gui.show();

    return app.exec();
}
// int main() {
    // AnchorList anchors = {{
    //     {
    //         .probe_id = 101, // FIXME
    //         .x = 0.0,
    //         .y = 0.0
    //     },
    //     {
    //         .probe_id = 102,
    //         .x = 10.0,
    //         .y = 0.0
    //     },
    //     {
    //         .probe_id = 103,
    //         .x = 5.0,
    //         .y = 8.0
    //     }
    // }};
    //
    // PositioningEngine positioning(PositioningConfig{}, anchors);
    // Error ec;
    // asio::io_context ioc;
    //
    // Station station(ioc, 8443, ec);
    //
    // if (ec) {
    //     std::cout << "Station initialization failed\n";
    //     return -1;
    // }
    //
    // station.start();
    //
    // std::jthread analysis_thread([&] {
    //     analysis_worker(station.measurements(), positioning);
    // });
    //
    // asio::signal_set signals(
    //     ioc, SIGINT, SIGTERM
    // );
    //
    // signals.async_wait(
    //     [&ioc, &station](
    //         const Error& e,
    //         int
    //     ) {
    //         if (!e) {
    //             std::cout << "Stopping station...\n";
    //
    //             station.stop();
    //             ioc.stop();
    //         }
    //     }
    // );
    //
    // constexpr unsigned int THREAD_COUNT = 4;
    //
    // std::vector<std::jthread> workers;
    // workers.reserve(THREAD_COUNT - 1);
    //
    // for (unsigned int i = 0;
    //      i < THREAD_COUNT - 1;
    //      ++i)
    // {
    //     workers.emplace_back([&ioc] {
    //         ioc.run();
    //     });
    // }
    //
    // std::cout << "Station listening on port 8443\n";
    //
    // // Main thread also participates in the event loop.
    // ioc.run();
    //
    // // io_context has stopped. Workers will now join
    // // when their jthreads are destroyed.
    //
    // station.stop();
    //
    // // Stop wakes the analysis thread. It drains
    // // remaining queued measurements before exiting.
    //
    //
    // return 0;
// }
