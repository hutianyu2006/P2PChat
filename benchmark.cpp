#include <steam_api.h>
#include <iostream>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include <thread>
#include <chrono>
#include <set>
#include <mutex>

// Protocol format: "ZCZC|{messageID}|{TTL}|{originalSender}|{MIME}|{content}|NNNN"
const std::string PROTOCOL_START = "ZCZC";
const std::string PROTOCOL_END = "NNNN";
const std::string PROTOCOL_DELIMITER = "|";
const int DEFAULT_TTL = 1;

// Message structure
struct Message {
    std::string messageID;
    int ttl;
    uint64 originalSender;
    std::string mimeType;
    std::string content;
};

class P2PTestSender {
private:
    uint64 mySteamID64 = 0;
    uint64 messageCounter = 0;
    CSteamID targetPeer;
    bool sessionEstablished = false;
    std::mutex sessionMutex;

    // Generate unique message ID
    std::string generateMessageID() {
        messageCounter++;
        std::ostringstream oss;
        oss << mySteamID64 << "-" << messageCounter;
        return oss.str();
    }

    // Encode message
    std::vector<uint8_t> encodeMessage(const Message& msg) {
        std::ostringstream oss;
        oss << PROTOCOL_START << PROTOCOL_DELIMITER
            << msg.messageID << PROTOCOL_DELIMITER
            << msg.ttl << PROTOCOL_DELIMITER
            << msg.originalSender << PROTOCOL_DELIMITER
            << msg.mimeType << PROTOCOL_DELIMITER
            << msg.content << PROTOCOL_DELIMITER
            << PROTOCOL_END;
        
        std::string message = oss.str();
        std::vector<uint8_t> bytes(message.begin(), message.end());
        return bytes;
    }

    // Send P2P packet
    bool sendP2PPacket(const std::vector<uint8_t>& data) {
        ISteamNetworking* networking = SteamNetworking();
        if (!networking) {
            return false;
        }

        return networking->SendP2PPacket(
            targetPeer,
            data.data(),
            static_cast<uint32>(data.size()),
            k_EP2PSendReliable,
            0
        );
    }

    // Process Steam callbacks
    void processCallbacks(int timeoutSeconds) {
        auto startTime = std::chrono::steady_clock::now();
        while (true) {
            SteamAPI_RunCallbacks();
            
            auto currentTime = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(currentTime - startTime).count();
            if (elapsed >= timeoutSeconds) {
                break;
            }
            
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

public:
    bool initialize() {
        std::cout << "Initializing Steam API..." << std::endl;
        
        if (!SteamAPI_Init()) {
            std::cerr << "Error: Failed to initialize Steam API" << std::endl;
            std::cerr << "Please ensure:" << std::endl;
            std::cerr << "1. Steam client is running" << std::endl;
            std::cerr << "2. steam_appid.txt exists with valid AppID" << std::endl;
            return false;
        }
        
        std::cout << "Steam API initialized successfully" << std::endl;

        ISteamUser* user = SteamUser();
        if (!user) {
            std::cerr << "Error: Failed to get SteamUser interface" << std::endl;
            SteamAPI_Shutdown();
            return false;
        }
        
        mySteamID64 = user->GetSteamID().ConvertToUint64();
        std::cout << "Your SteamID: " << mySteamID64 << std::endl;
        
        return true;
    }

    bool setTargetPeer(uint64 steamID) {
        targetPeer = CSteamID(steamID);
        std::cout << "Target peer set to: " << steamID << std::endl;
        return true;
    }

    bool readFileContent(const std::string& filepath, std::string& content) {
        std::ifstream file(filepath, std::ios::binary);
        if (!file.is_open()) {
            std::cerr << "Error: Cannot open file: " << filepath << std::endl;
            return false;
        }

        std::ostringstream oss;
        oss << file.rdbuf();
        content = oss.str();
        file.close();

        std::cout << "File loaded: " << filepath << " (" << content.size() << " bytes)" << std::endl;
        return true;
    }

    bool sendMessage(const std::string& mimeType, const std::string& content) {
        uint64_t totalPackets = 0;
        uint64_t successPackets = 0;
        uint64_t failedPackets = 0;
        
        auto startTime = std::chrono::steady_clock::now();
        auto lastReportTime = startTime;
        uint64_t lastReportPackets = 0;
        
        std::cout << "\n=== Benchmark Started ===" << std::endl;
        std::cout << "Press Ctrl+C to stop...\n" << std::endl;
        
        while(true) {
            Message msg;
            msg.messageID = generateMessageID();
            msg.ttl = DEFAULT_TTL;
            msg.originalSender = mySteamID64;
            msg.mimeType = mimeType;
            msg.content = content;

            std::vector<uint8_t> encodedMessage = encodeMessage(msg);
            
            totalPackets++;
            
            if (sendP2PPacket(encodedMessage)) {
                successPackets++;
            } else {
                failedPackets++;
            }
            
            // Process Steam callbacks
            SteamAPI_RunCallbacks();
            
            // Output statistics every second
            auto currentTime = std::chrono::steady_clock::now();
            auto timeSinceLastReport = std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - lastReportTime).count();
            
            if (timeSinceLastReport >= 1000) {
                auto totalElapsed = std::chrono::duration_cast<std::chrono::seconds>(currentTime - startTime).count();
                if (totalElapsed == 0) totalElapsed = 1;
                
                uint64_t packetsThisSecond = totalPackets - lastReportPackets;
                double successRate = (totalPackets > 0) ? (successPackets * 100.0 / totalPackets) : 0.0;
                double overallRate = totalPackets * 1.0 / totalElapsed;
                
                std::cout << "[" << totalElapsed << "s] "
                         << "Total: " << totalPackets 
                         << " | Success: " << successPackets
                         << " | Failed: " << failedPackets
                         << " | Rate: " << successRate << "%"
                         << " | Speed: " << packetsThisSecond << " pkt/s"
                         << " | Avg: " << overallRate << " pkt/s"
                         << std::endl;
                
                lastReportTime = currentTime;
                lastReportPackets = totalPackets;
            }
        }
        
        return true;
    }

    void shutdown() {
        SteamAPI_Shutdown();
        std::cout << "Steam API shutdown" << std::endl;
    }
};

void printUsage(const char* programName) {
    std::cout << "Usage: " << programName << " -t <testFile> -i <steamID>" << std::endl;
    std::cout << "  -t <testFile>  : Path to the test payload file" << std::endl;
    std::cout << "  -i <steamID>   : Target SteamID (receiver)" << std::endl;
    std::cout << "\nExample:" << std::endl;
    std::cout << "  " << programName << " -t message.txt -i 76561198012345678" << std::endl;
}

int main(int argc, char* argv[]) {
    std::string testFile;
    std::string steamIDStr;

    // Parse command line arguments
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        
        if (arg == "-t" && i + 1 < argc) {
            testFile = argv[++i];
        } else if (arg == "-i" && i + 1 < argc) {
            steamIDStr = argv[++i];
        } else if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        }
    }

    // Validate arguments
    if (testFile.empty() || steamIDStr.empty()) {
        std::cerr << "Error: Missing required arguments" << std::endl;
        printUsage(argv[0]);
        return 1;
    }

    uint64 targetSteamID = 0;
    try {
        targetSteamID = std::stoull(steamIDStr);
    } catch (...) {
        std::cerr << "Error: Invalid SteamID format: " << steamIDStr << std::endl;
        return 1;
    }

    std::cout << "=== P2P Test Sender ===" << std::endl;
    std::cout << "Test File: " << testFile << std::endl;
    std::cout << "Target SteamID: " << targetSteamID << std::endl;
    std::cout << "=======================" << std::endl << std::endl;

    // Initialize
    P2PTestSender sender;
    if (!sender.initialize()) {
        return 1;
    }

    // Set target
    if (!sender.setTargetPeer(targetSteamID)) {
        sender.shutdown();
        return 1;
    }

    // Read file content
    std::string content;
    if (!sender.readFileContent(testFile, content)) {
        sender.shutdown();
        return 1;
    }

    // Send message
    // Determine MIME type based on file extension
    std::string mimeType = "application/octet-stream";
    if (testFile.find(".txt") != std::string::npos) {
        mimeType = "text/plain";
    } else if (testFile.find(".json") != std::string::npos) {
        mimeType = "application/json";
    } else if (testFile.find(".xml") != std::string::npos) {
        mimeType = "application/xml";
    }

    if (!sender.sendMessage(mimeType, content)) {
        sender.shutdown();
        return 1;
    }

    std::cout << "\nTest completed successfully" << std::endl;
    sender.shutdown();
    return 0;
}
