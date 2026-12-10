// One web viewer's WebRTC connection, driven by bridge.py over pipes.
//
//   rtcpeer <maximum seconds> <STUN url>
//   stdin:  the viewer's offer, an empty line, then one message per line
//   stdout: the answer, an empty line, "open" once the data channel is usable, then "msg <text>" for each
//           message from the viewer (a fault command; bridge.py decides what it may do)
//
// A viewer message must be short text on one line, and at most one every MIN_GAP: anything else ends the
// connection. The process ends when the viewer leaves, sends something not allowed, never connects, the time
// is up or stdin closes.
// Ending the process is the whole cleanup, so one viewer cannot affect another or the gateway.
#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <variant>

using namespace std::chrono_literals;

static const size_t MAX_BUFFERED = 512 * 1024;     // a viewer this far behind misses messages
static const size_t MAX_MESSAGE = 256;             // a viewer message is a fault command: a few dozen bytes
static const auto MIN_GAP = 500ms;                 // between two viewer messages
static std::mutex out_mutex;

static void say(const std::string &text)
{
    std::lock_guard<std::mutex> lock(out_mutex);
    std::cout << text << std::flush;
}

static void leave(const char *why)
{
    static std::atomic_flag leaving = ATOMIC_FLAG_INIT;
    if (leaving.test_and_set()) std::this_thread::sleep_for(1h);       // the first caller ends the process
    std::cerr << "rtcpeer: " << why << std::endl;
    std::_Exit(0);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        std::cerr << "usage: rtcpeer <maximum seconds> <STUN url>" << std::endl;
        return 2;
    }
    const long seconds = std::strtol(argv[1], nullptr, 10);
    if (seconds <= 0) leave("no time left");
    rtc::InitLogger(rtc::LogLevel::Error, [](rtc::LogLevel, std::string message) {
        std::cerr << "rtcpeer: " << message << std::endl;      // stdout carries the protocol
    });

    std::string offer, line;
    while (std::getline(std::cin, line) && !line.empty()) offer += line + "\r\n";

    rtc::Configuration config;
    config.iceServers.emplace_back(argv[2]);
    auto pc = std::make_shared<rtc::PeerConnection>(config);
    std::shared_ptr<rtc::DataChannel> channel;
    std::mutex channel_mutex;
    std::atomic<bool> open{false};

    pc->onStateChange([](rtc::PeerConnection::State state) {
        if (state == rtc::PeerConnection::State::Failed) leave("connection failed");
        if (state == rtc::PeerConnection::State::Disconnected || state == rtc::PeerConnection::State::Closed)
            leave("viewer left");
    });
    pc->onGatheringStateChange([&](rtc::PeerConnection::GatheringState state) {
        if (state != rtc::PeerConnection::GatheringState::Complete) return;
        say(std::string(*pc->localDescription()) + "\r\n\r\n");
    });
    pc->onDataChannel([&](std::shared_ptr<rtc::DataChannel> incoming) {
        std::lock_guard<std::mutex> lock(channel_mutex);
        if (channel) leave("a second data channel");
        channel = incoming;
        channel->onMessage([](rtc::message_variant message) {
            static std::chrono::steady_clock::time_point last{};
            const auto *text = std::get_if<std::string>(&message);
            if (!text) leave("the viewer sent binary data");
            if (text->empty() || text->size() > MAX_MESSAGE) leave("the viewer sent a message of the wrong size");
            for (unsigned char c : *text)
                if (c < 0x20 || c > 0x7e) leave("the viewer sent a control or non-ASCII character");
            const auto now = std::chrono::steady_clock::now();
            if (last != std::chrono::steady_clock::time_point{} && now - last < MIN_GAP)
                leave("the viewer sent messages too fast");
            last = now;
            say("msg " + *text + "\n");
        });
        channel->onClosed([] { leave("viewer left"); });
        open = true;
        say("open\n");
    });
    try {
        pc->setRemoteDescription(rtc::Description(offer, "offer"));
    } catch (const std::exception &) {
        leave("unusable offer");
    }

    std::thread([&, seconds] {
        std::this_thread::sleep_for(30s);
        if (!open) leave("never connected");
        std::this_thread::sleep_for(std::chrono::seconds(seconds > 30 ? seconds - 30 : 0));
        leave("time is up");
    }).detach();

    while (std::getline(std::cin, line)) {
        std::lock_guard<std::mutex> lock(channel_mutex);
        if (!channel || !channel->isOpen() || channel->bufferedAmount() > MAX_BUFFERED) continue;
        try {
            channel->send(line);
        } catch (const std::exception &) {
            leave("send failed");
        }
    }
    leave("gateway side closed");
}
