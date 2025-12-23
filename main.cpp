#include <steam_api.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <cstring>
#include <vector>
#include <sstream>
#include <fstream>
#include <set>
#include <mutex>
#include <random>
#include <ctime>

// Protocol format: "ZCZC|{messageID}|{TTL}|{originalSender}|{MIME}|{content}|NNNN"
// Use | as delimiter to avoid confusion with content
const std::string PROTOCOL_START = "ZCZC";
const std::string PROTOCOL_END = "NNNN";
const std::string PROTOCOL_DELIMITER = "|";
const int DEFAULT_TTL = 5;  // Default TTL value
const std::string MESSAGE_ID_FILE = "message_counter.dat";

// Message structure
struct Message {
    std::string messageID;
    int ttl;
    uint64 originalSender;
    std::string mimeType;
    std::string content;
};

class P2PChatApp {
private:
    std::vector<CSteamID> connectedPeers;  // List of connected peers
    bool running = true;
    
    // Message tracking: prevent duplicate forwarding
    std::set<std::string> receivedMessages;
    std::mutex messageTrackMutex;
    
    // Message ID counter (persistent)
    uint64 messageCounter = 0;
    std::mutex counterMutex;
    
    // Cached SteamID (avoid repeated Steam API calls)
    uint64 mySteamID64 = 0;

    // Load message counter
    void loadMessageCounter() {
        std::ifstream file(MESSAGE_ID_FILE, std::ios::binary);
        if (file.is_open()) {
            file.read(reinterpret_cast<char*>(&messageCounter), sizeof(messageCounter));
            file.close();
            std::cout << "Loaded message counter: " << messageCounter << std::endl;
        } else {
            messageCounter = 0;
            std::cout << "Message counter initialized to 0" << std::endl;
        }
    }
    
    // Save message counter
    void saveMessageCounter() {
        std::ofstream file(MESSAGE_ID_FILE, std::ios::binary);
        if (file.is_open()) {
            file.write(reinterpret_cast<const char*>(&messageCounter), sizeof(messageCounter));
            file.close();
        }
    }
    
    // Generate unique message ID
    std::string generateMessageID() {
        std::lock_guard<std::mutex> lock(counterMutex);
        messageCounter++;
        saveMessageCounter();
        
        std::ostringstream oss;
        oss << mySteamID64 << "-" << messageCounter;
        return oss.str();
    }
    
    // Steam P2P Session Request callback
    STEAM_CALLBACK(P2PChatApp, OnP2PSessionRequest, P2PSessionRequest_t) {
        ISteamNetworking* networking = SteamNetworking();
        if (networking) {
            // Automatically accept all P2P session requests
            networking->AcceptP2PSessionWithUser(pParam->m_steamIDRemote);
            
            // Add to connection list
            CSteamID remoteID = pParam->m_steamIDRemote;
            bool alreadyConnected = false;
            for (const auto& peer : connectedPeers) {
                if (peer == remoteID) {
                    alreadyConnected = true;
                    break;
                }
            }
            if (!alreadyConnected) {
                connectedPeers.push_back(remoteID);
                std::cout << "\nP2P session request from: " << remoteID.ConvertToUint64();
                std::cout << " - Auto accepted. Connected peers: " << connectedPeers.size() << std::endl;
            }
            std::cout << "> " << std::flush;
        }
    }

    STEAM_CALLBACK(P2PChatApp, OnP2PSessionConnectFail, P2PSessionConnectFail_t) {
        std::cerr << "\nP2P connection failed with user: " << pParam->m_steamIDRemote.ConvertToUint64();
        std::cerr << " Error: " << (int)pParam->m_eP2PSessionError << std::endl;
        std::cout << "> " << std::flush;
    }

    // Encode message: ZCZC|{messageID}|{TTL}|{originalSender}|{MIME}|{content}|NNNN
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

    // Decode message
    bool decodeMessage(const uint8_t* data, uint32 size, Message& msg) {
        std::string message(reinterpret_cast<const char*>(data), size);
        
        // Check protocol header
        if (message.find(PROTOCOL_START) != 0) {
            return false;
        }
        
        // Check protocol footer
        size_t endPos = message.rfind(PROTOCOL_DELIMITER + PROTOCOL_END);
        if (endPos == std::string::npos) {
            return false;
        }
        
        // Extract payload: remove "ZCZC|" from start and "|NNNN" from end
        size_t payloadStart = PROTOCOL_START.length() + PROTOCOL_DELIMITER.length();
        std::string payload = message.substr(payloadStart, endPos - payloadStart);
        
        // Split by delimiter
        std::vector<std::string> parts;
        size_t start = 0;
        size_t delimPos;
        while ((delimPos = payload.find(PROTOCOL_DELIMITER, start)) != std::string::npos) {
            parts.push_back(payload.substr(start, delimPos - start));
            start = delimPos + PROTOCOL_DELIMITER.length();
        }
        // Last part (content)
        parts.push_back(payload.substr(start));
        
        // Should have at least 5 parts: messageID, TTL, originalSender, MIME, content
        if (parts.size() < 5) {
            return false;
        }
        
        try {
            msg.messageID = parts[0];
            msg.ttl = std::stoi(parts[1]);
            msg.originalSender = std::stoull(parts[2]);
            msg.mimeType = parts[3];
            
            // Content might contain delimiters, so join remaining parts
            msg.content = parts[4];
            for (size_t i = 5; i < parts.size(); ++i) {
                msg.content += PROTOCOL_DELIMITER + parts[i];
            }
            
            return true;
        } catch (...) {
            return false;
        }
    }

    // Send message to a single peer
    bool sendP2PPacketToPeer(const CSteamID& peerID, const std::vector<uint8_t>& data) {
        ISteamNetworking* networking = SteamNetworking();
        if (!networking) {
            return false;
        }

        return networking->SendP2PPacket(
            peerID,
            data.data(),
            static_cast<uint32>(data.size()),
            k_EP2PSendReliable,
            0
        );
    }
    
    // Broadcast message to all connected peers (except excluded peer)
    void broadcastMessage(const std::vector<uint8_t>& data, const CSteamID* excludePeer = nullptr) {
        if (connectedPeers.empty()) {
            std::cout << "No peers connected for broadcasting" << std::endl;
            return;
        }
        
        int sentCount = 0;
        for (const auto& peer : connectedPeers) {
            // Skip the excluded peer (usually the message source)
            if (excludePeer && peer == *excludePeer) {
                continue;
            }
            
            if (sendP2PPacketToPeer(peer, data)) {
                sentCount++;
            }
        }
        
        if (sentCount > 0) {
            std::cout << "[Broadcast] Forwarded to " << sentCount << " peer(s)" << std::endl;
        }
    }
    
    // Create and send new message (original message)
    bool sendNewMessage(const std::string& mimeType, const std::string& content) {
        if (connectedPeers.empty()) {
            std::cerr << "Error: No peers connected" << std::endl;
            return false;
        }
        
        Message msg;
        msg.messageID = generateMessageID();
        msg.ttl = DEFAULT_TTL;
        msg.originalSender = mySteamID64;
        msg.mimeType = mimeType;
        msg.content = content;
        
        // Record the sent message
        {
            std::lock_guard<std::mutex> lock(messageTrackMutex);
            receivedMessages.insert(msg.messageID);
        }
        
        std::vector<uint8_t> encodedMessage = encodeMessage(msg);
        broadcastMessage(encodedMessage, nullptr);
        
        std::cout << "[Sent] MsgID: " << msg.messageID << ", TTL: " << msg.ttl << std::endl;
        return true;
    }
    
    // Forward message (relay)
    void relayMessage(const Message& msg, const CSteamID& fromPeer) {
        // Check TTL
        if (msg.ttl <= 0) {
            std::cout << "[Dropped] Message " << msg.messageID << " - TTL expired" << std::endl;
            return;
        }
        
        // Create new message copy with TTL decremented by 1
        Message relayMsg = msg;
        relayMsg.ttl = msg.ttl - 1;
        
        // Forward to other peers (exclude source peer)
        std::vector<uint8_t> encodedMessage = encodeMessage(relayMsg);
        broadcastMessage(encodedMessage, &fromPeer);
        
        std::cout << "[Relay] MsgID: " << msg.messageID << ", TTL: " 
                  << msg.ttl << " -> " << relayMsg.ttl << std::endl;
    }

    // Receive P2P messages
    void receiveP2PMessages() {
        ISteamNetworking* networking = SteamNetworking();
        if (!networking) {
            return;
        }

        uint32 messageSize;
        while (networking->IsP2PPacketAvailable(&messageSize, 0)) {
            std::vector<uint8_t> buffer(messageSize);
            CSteamID senderID;
            uint32 bytesRead;

            if (networking->ReadP2PPacket(buffer.data(), messageSize, &bytesRead, &senderID, 0)) {
                // Auto-accept connection from this user if not already connected
                bool alreadyConnected = false;
                for (const auto& peer : connectedPeers) {
                    if (peer == senderID) {
                        alreadyConnected = true;
                        break;
                    }
                }
                
                if (!alreadyConnected) {
                    connectedPeers.push_back(senderID);
                    std::cout << "\nIncoming connection from: " << senderID.ConvertToUint64() 
                              << ". Connected peers: " << connectedPeers.size() << std::endl;
                    std::cout << "> " << std::flush;
                }

                // Parse message
                Message msg;
                if (decodeMessage(buffer.data(), bytesRead, msg)) {
                    // Check if this message has been processed (prevent loops)
                    bool isNewMessage = false;
                    {
                        std::lock_guard<std::mutex> lock(messageTrackMutex);
                        if (receivedMessages.find(msg.messageID) == receivedMessages.end()) {
                            receivedMessages.insert(msg.messageID);
                            isNewMessage = true;
                        }
                    }
                    
                    if (isNewMessage) {
                        // Display message
                        std::cout << "\n[From: " << msg.originalSender << ", Via: " 
                                  << senderID.ConvertToUint64() << "] "
                                  << "(" << msg.mimeType << "): " << msg.content << std::endl;
                        std::cout << "[MsgID: " << msg.messageID << ", TTL: " << msg.ttl << "]" << std::endl;
                        
                        // Forward message (controlled flooding)
                        relayMessage(msg, senderID);
                    } else {
                        std::cout << "\n[Duplicate] Message " << msg.messageID 
                                  << " already received, not relaying" << std::endl;
                    }
                    
                    std::cout << "> " << std::flush;
                } else {
                    std::cerr << "\nError: Failed to parse message from " 
                              << senderID.ConvertToUint64() << std::endl;
                    std::cout << "> " << std::flush;
                }
            }
        }
    }

    // Process Steam callbacks
    void processCallbacks() {
        while (running) {
            SteamAPI_RunCallbacks();
            receiveP2PMessages();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

public:
    bool initialize() {
        std::cout << "Initializing Steam API..." << std::endl;
        
        // Initialize Steam API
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
        
        std::cout << "Got SteamUser interface" << std::endl;
        mySteamID64 = user->GetSteamID().ConvertToUint64();

        // Load message counter
        loadMessageCounter();
        
        std::cout << "\n=== Steamworks P2P Chat with Controlled Flooding ===" << std::endl;
        std::cout << "Your SteamID: " << mySteamID64 << std::endl;
        std::cout << "Message ID Counter: " << messageCounter << std::endl;
        std::cout << "Default TTL: " << DEFAULT_TTL << std::endl;
        std::cout << "======================================================" << std::endl << std::endl;
        return true;
    }

    void run() {
        std::cout << "Starting run() method..." << std::endl;
        
        // Start callback processing thread
        std::cout << "Creating callback thread..." << std::endl;
        std::thread callbackThread(&P2PChatApp::processCallbacks, this);
        std::cout << "Callback thread created" << std::endl;

        std::cout << "\nCommands:" << std::endl;
        std::cout << "  /connect <SteamID>  - Connect to a peer" << std::endl;
        std::cout << "  /peers              - List connected peers" << std::endl;
        std::cout << "  /status             - Show relay status" << std::endl;
        std::cout << "  /help               - Show this help" << std::endl;
        std::cout << "  /quit or /exit      - Exit program" << std::endl;
        std::cout << "\nEnter /connect <SteamID> to connect to peers, then type messages to broadcast." << std::endl;
        std::cout << "> " << std::flush;

        std::string input;
        while (running && std::getline(std::cin, input)) {
            if (input.empty()) {
                std::cout << "> " << std::flush;
                continue;
            }

            // Check for special commands
            if (input == "/quit" || input == "/exit") {
                running = false;
                break;
            }

            if (input == "/help") {
                std::cout << "Commands:" << std::endl;
                std::cout << "  /connect <SteamID>  - Connect to a peer" << std::endl;
                std::cout << "  /peers              - List connected peers" << std::endl;
                std::cout << "  /status             - Show relay status" << std::endl;
                std::cout << "  /help               - Show this help" << std::endl;
                std::cout << "  /quit or /exit      - Exit program" << std::endl;
                std::cout << "> " << std::flush;
                continue;
            }

            if (input == "/peers") {
                if (connectedPeers.empty()) {
                    std::cout << "No peers connected" << std::endl;
                } else {
                    std::cout << "Connected peers (" << connectedPeers.size() << "):" << std::endl;
                    for (size_t i = 0; i < connectedPeers.size(); ++i) {
                        std::cout << "  " << (i + 1) << ". " << connectedPeers[i].ConvertToUint64() << std::endl;
                    }
                }
                std::cout << "> " << std::flush;
                continue;
            }

            if (input == "/status") {
                std::cout << "=== Relay Status ===" << std::endl;
                std::cout << "Connected Peers: " << connectedPeers.size() << std::endl;
                std::cout << "Messages Tracked: " << receivedMessages.size() << std::endl;
                std::cout << "Message Counter: " << messageCounter << std::endl;
                std::cout << "Default TTL: " << DEFAULT_TTL << std::endl;
                std::cout << "====================" << std::endl;
                std::cout << "> " << std::flush;
                continue;
            }

            if (input.substr(0, 9) == "/connect ") {
                std::string steamIDStr = input.substr(9);
                try {
                    uint64 steamID64 = std::stoull(steamIDStr);
                    CSteamID targetID = CSteamID(steamID64);
                    
                    // Check if already connected
                    bool alreadyConnected = false;
                    for (const auto& peer : connectedPeers) {
                        if (peer == targetID) {
                            alreadyConnected = true;
                            break;
                        }
                    }
                    
                    if (alreadyConnected) {
                        std::cout << "Already connected to " << steamID64 << std::endl;
                    } else {
                        connectedPeers.push_back(targetID);
                        std::cout << "Added peer: " << steamID64 << std::endl;
                        std::cout << "Connected peers: " << connectedPeers.size() << std::endl;
                        std::cout << "Send a message to initiate P2P connection" << std::endl;
                    }
                } catch (...) {
                    std::cerr << "Error: Invalid SteamID" << std::endl;
                }
                std::cout << "> " << std::flush;
                continue;
            }

            // Send text message (broadcast to all peers)
            if (sendNewMessage("text/plain", input)) {
                std::cout << "> " << std::flush;
            } else {
                std::cerr << "Send failed. Connect to peers first with /connect <SteamID>" << std::endl;
                std::cout << "> " << std::flush;
            }
        }

        // Wait for callback thread to finish
        if (callbackThread.joinable()) {
            callbackThread.join();
        }
    }

    void shutdown() {
        running = false;
        SteamAPI_Shutdown();
        std::cout << "Steam API shutdown" << std::endl;
    }
};

int main(int argc, char* argv[]) {
    P2PChatApp app;

    if (!app.initialize()) {
        return 1;
    }

    app.run();
    app.shutdown();

    return 0;
}
