// Feasibility test of libdatachannel on QNX.
//   rtctest loop                                   two peers in this process
//   rtctest answer <offer> <answer> <seconds>      answers a browser offer and echoes its messages
#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

static int loop()
{
    rtc::Configuration config;
    auto a = std::make_shared<rtc::PeerConnection>(config);
    auto b = std::make_shared<rtc::PeerConnection>(config);
    a->onLocalDescription([&](rtc::Description d) { b->setRemoteDescription(d); });
    b->onLocalDescription([&](rtc::Description d) { a->setRemoteDescription(d); });
    a->onLocalCandidate([&](rtc::Candidate c) { b->addRemoteCandidate(c); });
    b->onLocalCandidate([&](rtc::Candidate c) { a->addRemoteCandidate(c); });

    std::shared_ptr<rtc::DataChannel> in;
    std::atomic<int> echoed{0};
    std::atomic<long long> echoed_bytes{0};
    b->onDataChannel([&](std::shared_ptr<rtc::DataChannel> dc) {
        in = dc;
        in->onMessage([&](rtc::message_variant m) { in->send(std::move(m)); });
    });
    auto start = Clock::now();
    auto out = a->createDataChannel("loop");
    out->onMessage([&](rtc::message_variant m) {
        if (auto *s = std::get_if<std::string>(&m)) echoed_bytes += s->size();
        echoed++;
    });

    while (!out->isOpen() && Clock::now() - start < 15s) std::this_thread::sleep_for(10ms);
    if (!out->isOpen()) { std::cout << "FAIL: channel did not open" << std::endl; return 1; }
    auto opened = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    std::cout << "channel open after " << opened << " ms" << std::endl;

    const int count = 1000;
    const std::string payload(10000, 'x');
    auto sending = Clock::now();
    for (int i = 0; i < count; i++) out->send(payload);
    while (echoed < count && Clock::now() - sending < 30s) std::this_thread::sleep_for(5ms);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - sending).count();
    std::cout << echoed << "/" << count << " messages came back (" << echoed_bytes << " bytes) in " << ms
              << " ms" << std::endl;
    bool ok = echoed == count && echoed_bytes == (long long)count * (long long)payload.size();
    std::cout << (ok ? "PASS" : "FAIL") << std::endl;
    a->close();
    b->close();
    return ok ? 0 : 1;
}

static int answer(const char *offer_path, const char *answer_path, int seconds)
{
    std::stringstream offer;
    offer << std::ifstream(offer_path).rdbuf();

    rtc::Configuration config;
    auto pc = std::make_shared<rtc::PeerConnection>(config);
    std::shared_ptr<rtc::DataChannel> channel;
    std::atomic<int> received{0};

    pc->onStateChange([](rtc::PeerConnection::State s) { std::cout << "state " << s << std::endl; });
    pc->onGatheringStateChange([&](rtc::PeerConnection::GatheringState s) {
        if (s != rtc::PeerConnection::GatheringState::Complete) return;
        std::ofstream(answer_path) << std::string(*pc->localDescription());
        std::cout << "answer written" << std::endl;
    });
    pc->onDataChannel([&](std::shared_ptr<rtc::DataChannel> dc) {
        channel = dc;
        std::cout << "data channel '" << dc->label() << "'" << std::endl;
        channel->onMessage([&](rtc::message_variant m) {
            received++;
            channel->send(std::move(m));
        });
    });
    pc->setRemoteDescription(rtc::Description(offer.str(), "offer"));

    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    rtc::Candidate local, remote;
    if (pc->getSelectedCandidatePair(&local, &remote))
        std::cout << "path " << std::string(local) << " <-> " << std::string(remote) << std::endl;
    std::cout << "echoed " << received << " messages" << std::endl;
    pc->close();
    return 0;
}

int main(int argc, char **argv)
{
    rtc::InitLogger(rtc::LogLevel::Warning);
    int result = 2;
    if (argc == 2 && std::string(argv[1]) == "loop") result = loop();
    else if (argc == 5 && std::string(argv[1]) == "answer") result = answer(argv[2], argv[3], std::stoi(argv[4]));
    rtc::Cleanup().wait_for(10s);
    return result;
}
