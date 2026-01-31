#include "udp.hpp"
#pragma pack(push, 1)
#include "corsa.hpp"
#pragma pack(pop)

#include <cerrno>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>

namespace {
constexpr u_short kAcPort = 9996;
constexpr int kTelemetryLines = 14;

std::string safe_str(const char *buf, size_t len) {
    size_t n = strnlen(buf, len);
    return std::string(buf, n);
}

void print_array4(const float v[4]) {
    std::cout << "[" << v[0] << ", " << v[1] << ", " << v[2] << ", " << v[3] << "]";
}

void clear_line() {
    std::cout << "\r\033[2K";
}

void print_telemetry(const RTCarInfo &info) {
    clear_line();
    std::cout << "Live Telemetry\n";

    clear_line();
    std::cout << "Speed: " << info.speed_Kmh << " km/h | " << info.speed_Mph << " mph | " << info.speed_Ms << " m/s\n";

    clear_line();
    std::cout << "RPM: " << info.engineRPM << " | Gear: " << info.gear << " | Steer: " << info.steer << "\n";

    clear_line();
    std::cout << "Gas: " << info.gas << " | Brake: " << info.brake << " | Clutch: " << info.clutch << "\n";

    clear_line();
    std::cout << "ABS: " << info.isAbsEnabled << " (" << info.isAbsInAction << ")"
              << " | TC: " << info.isTcEnabled << " (" << info.isTcInAction << ")"
              << " | Pit: " << info.isInPit << " | Limiter: " << info.isEngineLimiterOn << "\n";

    clear_line();
    std::cout << "G (v/h/f): " << info.accG_vertical << ", " << info.accG_horizontal << ", " << info.accG_frontal << "\n";

    clear_line();
    std::cout << "Lap: " << info.lapTime << " | Last: " << info.lastLap << " | Best: " << info.bestLap
              << " | Count: " << info.lapCount << "\n";

    clear_line();
    std::cout << "Car pos: " << info.carPositionNormalized << " | Slope: " << info.carSlope << "\n";

    clear_line();
    std::cout << "Coords: [" << info.carCoordinates[0] << ", " << info.carCoordinates[1] << ", " << info.carCoordinates[2] << "]\n";

    clear_line();
    std::cout << "Wheel ang speed: ";
    print_array4(info.wheelAngularSpeed);
    std::cout << "\n";

    clear_line();
    std::cout << "Slip angle: ";
    print_array4(info.slipAngle);
    std::cout << "\n";

    clear_line();
    std::cout << "Slip ratio: ";
    print_array4(info.slipRatio);
    std::cout << "\n";

    clear_line();
    std::cout << "Tyre slip: ";
    print_array4(info.tyreSlip);
    std::cout << "\n";

    clear_line();
    std::cout << "Load: ";
    print_array4(info.load);
    std::cout << "\n";
}
} // namespace

int main(int argc, char **argv) {
    const std::string server_ip = (argc > 1) ? argv[1] : "127.0.0.1";

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock == INVALID_SOCKET) {
        std::cerr << "Failed to create socket\n";
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(kAcPort);
    if (inet_pton(AF_INET, server_ip.c_str(), &server.sin_addr) != 1) {
        std::cerr << "Invalid server IP: " << server_ip << "\n";
        return 1;
    }

#ifndef WIN32
    timeval timeout{};
    timeout.tv_sec = 2;
    timeout.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif

    handshake hello{};
    hello.id = eIPhoneDevice;
    hello.ver = 1;
    hello.opId = HANDSHAKE;
    if (sendto(sock, reinterpret_cast<const char *>(&hello), sizeof(hello), 0,
               reinterpret_cast<sockaddr *>(&server), sizeof(server)) == SOCKET_ERROR) {
        std::cerr << "Handshake send failed\n";
        return 1;
    }

    handshakeResponse response{};
    socklen_t slen = sizeof(server);
    ssize_t recv_len = recvfrom(sock, reinterpret_cast<char *>(&response), sizeof(response), 0,
                                reinterpret_cast<sockaddr *>(&server), &slen);
    if (recv_len < static_cast<ssize_t>(sizeof(response))) {
        std::cerr << "Handshake response failed";
#ifndef WIN32
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            std::cerr << " (timeout)";
        }
#endif
        std::cerr << "\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Connected to Assetto Corsa on " << server_ip << ":" << kAcPort << "\n";
    std::cout << "Car: " << safe_str(response.carName, sizeof(response.carName)) << "\n";
    std::cout << "Driver: " << safe_str(response.driverName, sizeof(response.driverName)) << "\n";
    std::cout << "Track: " << safe_str(response.trackName, sizeof(response.trackName)) << "\n";
    std::cout << "Track config: " << safe_str(response.trackConfig, sizeof(response.trackConfig)) << "\n";
    std::cout << "Server identifier: " << response.identifier << " | version: " << response.version << "\n\n";

    handshake subscribe{};
    subscribe.id = eIPhoneDevice;
    subscribe.ver = 1;
    subscribe.opId = SUBSCRIBE_UPDATE;
    if (sendto(sock, reinterpret_cast<const char *>(&subscribe), sizeof(subscribe), 0,
               reinterpret_cast<sockaddr *>(&server), sizeof(server)) == SOCKET_ERROR) {
        std::cerr << "Subscribe send failed\n";
        return 1;
    }

    bool first = true;
    while (true) {
        RTCarInfo info{};
        recv_len = recvfrom(sock, reinterpret_cast<char *>(&info), sizeof(info), 0,
                            reinterpret_cast<sockaddr *>(&server), &slen);
        if (recv_len <= 0) {
            std::cerr << "Connection lost";
#ifndef WIN32
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                std::cerr << " (timeout)";
            }
#endif
            std::cerr << "\n";
            break;
        }

        if (info.identifier != 'a') {
            continue;
        }

        if (!first) {
            std::cout << "\033[" << kTelemetryLines << "A";
        }
        print_telemetry(info);
        std::cout.flush();
        first = false;
    }

#ifdef WIN32
    closesocket(sock);
#else
    close(sock);
#endif
    return 0;
}
