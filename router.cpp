// router.cpp
// Programming Project #4: Routing
// Author: Caden Nubel

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

#include "logging.h"

const std::regex INTERFACE_RE(
    R"(\s*([a-zA-Z0-9]+)\s+(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})/(\d{1,2})\s*)");

const std::regex ROUTE_RE(
    R"(\s*(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})/(\d{1,2})\s+(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})\s*)");

const std::regex IP_RE(
    R"((\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3}))");

const uint32_t IS_LOCAL = 0;

struct Route {
    std::string interfaceName;
    uint32_t    networkAddress;
    int         netmaskLength;
    uint32_t    nextHop;
};

using RouteTable = std::vector<Route>;

// Dotted decimal -> 32-bit.  "138.67.1.2" -> 0x8A430102
uint32_t dotTo32(const std::string& dotted)
{
    std::smatch m;
    if (!std::regex_match(dotted, m, IP_RE)) {
        ERROR << "Bad IP address: " << dotted << ENDL;
        return 0;
    }

    uint32_t a = std::stoul(m[1].str());
    uint32_t b = std::stoul(m[2].str());
    uint32_t c = std::stoul(m[3].str());
    uint32_t d = std::stoul(m[4].str());

    return (a << 24) | (b << 16) | (c << 8) | d;
}

// 32-bit -> dotted decimal.  0x8A430102 -> "138.67.1.2"
std::string u32ToDot(uint32_t ip)
{
    std::string result;
    for (int i = 1; i <= 4; i++) {
        uint32_t octet = (ip >> (8 * (4 - i))) & 0xFF;
        result += std::to_string(octet);
        if (i < 4) result += ".";
    }
    return result;
}

// Prefix length -> netmask.  24 -> 0xFFFFFF00. /0 is handled separately
// because shifting a 32-bit value by 32 is undefined behavior.
uint32_t prefixToMask(int prefixLen)
{
    if (prefixLen == 0) return 0;
    return 0xFFFFFFFFu << (32 - prefixLen);
}

// Read the interface config file. Each interface becomes a LOCAL route.
void readConfig(const std::string& filename, RouteTable& table)
{
    std::ifstream file(filename);
    if (!file) {
        FATAL << "Cannot open " << filename << ENDL;
        exit(EXIT_FAILURE);
    }

    std::string line;
    while (std::getline(file, line)) {
        std::smatch m;
        if (std::regex_match(line, m, INTERFACE_RE)) {
            Route r;
            r.interfaceName  = m[1].str();
            r.networkAddress = dotTo32(m[2].str());
            r.netmaskLength  = std::stoi(m[3].str());
            r.nextHop        = IS_LOCAL;
            table.push_back(r);
        }
        else {
            DEBUG << "Skipping line: " << line << ENDL;
        }
    }
}

// Read the route table file. Each line becomes a REMOTE route.
void readRoutes(const std::string& filename, RouteTable& table)
{
    std::ifstream file(filename);
    if (!file) {
        FATAL << "Cannot open " << filename << ENDL;
        exit(EXIT_FAILURE);
    }

    std::string line;
    while (std::getline(file, line)) {
        std::smatch m;
        if (std::regex_match(line, m, ROUTE_RE)) {
            Route r;
            r.interfaceName  = "";
            r.networkAddress = dotTo32(m[1].str());
            r.netmaskLength  = std::stoi(m[2].str());
            r.nextHop        = dotTo32(m[3].str());
            table.push_back(r);
        }
        else {
            DEBUG << "Skipping line: " << line << ENDL;
        }
    }
}

// Debug helper: log every route in the table, one per line.
void dump(const RouteTable& table)
{
    for (const Route& route : table) {
        std::string where = (route.nextHop == IS_LOCAL) ? "local " + route.interfaceName
                                                         : "via " + u32ToDot(route.nextHop);
        DEBUG << u32ToDot(route.networkAddress) << "/" << route.netmaskLength << " " << where << ENDL;
    }
}


int selectRoute(const RouteTable& table, uint32_t ip, bool localOnly)
{
    int best = -1;

    for (size_t i = 0; i < table.size(); i++) {
        const Route& route = table[i];

        if (localOnly && route.nextHop != IS_LOCAL) continue;

        uint32_t mask = prefixToMask(route.netmaskLength);
        if ((ip & mask) != (route.networkAddress & mask)) continue;

        if (best == -1 || route.netmaskLength > table[best].netmaskLength) {
            best = static_cast<int>(i);
        }
    }
    return best;
}


std::string routePacket(const RouteTable& table, uint32_t dest)
{
    int best = selectRoute(table, dest, false);
    if (best == -1) {
        return u32ToDot(dest) + ": unreachable";
    }

    std::string interfaceName = table[best].interfaceName;
    uint32_t    nextHop = dest;

    if (table[best].nextHop != IS_LOCAL) {
        nextHop = table[best].nextHop;
        int local = selectRoute(table, nextHop, true);
        if (local == -1) {
            ERROR << "Next hop " << u32ToDot(nextHop) << " is not on a local subnet" << ENDL;
            return u32ToDot(dest) + ": unreachable";
        }
        interfaceName = table[local].interfaceName;
    }

    return u32ToDot(dest) + ": " + interfaceName + " -> " + u32ToDot(nextHop);
}

// Print the command line usage message and exit.
void usage(const char* prog)
{
    std::cerr << "Usage: " << prog
              << " -c <config file> -r <route file>"
              << " [-i <input file>] [-o <output file>] [-d <debug level 0-6>]"
              << std::endl;
    exit(EXIT_FAILURE);
}

// Parse arguments, build the routing table, then route each input address.
int main(int argc, char* argv[])
{
    LOG_LEVEL = 4;

    std::string configFile;
    std::string routeFile;
    std::string inputFile;
    std::string outputFile;

    int opt = 0;
    try {
        while ((opt = getopt(argc, argv, "c:r:i:o:d:")) != -1) {
            switch (opt) {
                case 'c':
                    configFile = optarg;
                    break;
                case 'r':
                    routeFile = optarg;
                    break;
                case 'i':
                    inputFile = optarg;
                    break;
                case 'o':
                    outputFile = optarg;
                    break;
                case 'd':
                    LOG_LEVEL = std::stoi(optarg);
                    if (LOG_LEVEL < 0 || LOG_LEVEL > 6) {
                        std::cerr << "Debug level must be between 0 and 6" << std::endl;
                        usage(argv[0]);
                    }
                    break;
                case '?':
                default:
                    usage(argv[0]);
            }
        }
    }
    catch (std::exception& e) {
        FATAL << "Invalid command line arguments: " << e.what() << ENDL;
        usage(argv[0]);
    }

    if (configFile.empty() || routeFile.empty()) {
        FATAL << "-c <config file> and -r <route file> are both required" << ENDL;
        usage(argv[0]);
    }

    RouteTable table;
    readConfig(configFile, table);
    readRoutes(routeFile, table);
    dump(table);

    std::ifstream inFile;
    if (!inputFile.empty()) {
        inFile.open(inputFile);
        if (!inFile) {
            FATAL << "Cannot open input file " << inputFile << ENDL;
            exit(EXIT_FAILURE);
        }
    }
    std::istream& in = inputFile.empty() ? std::cin : inFile;

    std::ofstream outFile;
    if (!outputFile.empty()) {
        outFile.open(outputFile);
        if (!outFile) {
            FATAL << "Cannot open output file " << outputFile << ENDL;
            exit(EXIT_FAILURE);
        }
    }
    std::ostream& out = outputFile.empty() ? std::cout : outFile;

    std::string line;
    while (std::getline(in, line)) {
        //remove spaces
        std::istringstream iss(line);
        std::string ip;
        iss >> ip;
        if (ip.empty() || ip[0] == '#') continue;

        uint32_t dest = dotTo32(ip);
        out << routePacket(table, dest) << "\n";
    }

    return 0;
}
