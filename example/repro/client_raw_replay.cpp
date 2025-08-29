// TCP raw replay client: connects to a WebSocket server and writes bytes
// from a file to the socket, optionally in fixed-size chunks with delay.
// Intended to replay application-layer bytes extracted from a plaintext
// WebSocket PCAP (client->server direction), including the HTTP upgrade
// and subsequent frames.

#include <boost/asio.hpp>
#include <fstream>
#include <iostream>
#include <thread>

namespace net = boost::asio;
using tcp = net::ip::tcp;

int main(int argc, char** argv)
{
    if(argc < 4)
    {
        std::cerr << "Usage: beast_pmd_client_raw <host> <port> <binfile> [chunk_bytes] [delay_ms]\n";
        std::cerr << "  binfile: binary blob of client->server TCP payload (concatenated)\n";
        std::cerr << "  chunk_bytes: send in fixed-size chunks (default: all at once)\n";
        std::cerr << "  delay_ms: sleep between chunks (default: 0)\n";
        return 64;
    }

    std::string host = argv[1];
    std::string port = argv[2];
    std::string path = argv[3];
    std::size_t chunk = (argc > 4) ? static_cast<std::size_t>(std::stoul(argv[4])) : 0;
    unsigned delay_ms = (argc > 5) ? static_cast<unsigned>(std::stoul(argv[5])) : 0;

    try
    {
        // Load file
        std::ifstream ifs(path, std::ios::binary);
        if(!ifs)
        {
            std::cerr << "Cannot open file: " << path << std::endl;
            return 66;
        }
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(ifs)), {});
        std::cout << "Loaded " << data.size() << " bytes from " << path << std::endl;
        if(data.empty())
        {
            std::cerr << "File is empty." << std::endl;
            return 65;
        }

        net::io_context ioc;
        tcp::resolver res{ioc};
        tcp::socket sock{ioc};

        auto const results = res.resolve(host, port);
        net::connect(sock, results);
        sock.set_option(tcp::no_delay(true));
        std::cout << "Connected to " << host << ":" << port << std::endl;

        // Reader thread to drain server responses to avoid backpressure
        std::atomic<bool> stop{false};
        std::thread reader([&]
        {
            std::array<unsigned char, 4096> buf{};
            boost::system::error_code ec;
            while(!stop.load())
            {
                auto n = sock.read_some(net::buffer(buf), ec);
                if(ec)
                    break;
                (void)n; // discard
            }
        });

        // Write data
        boost::system::error_code ec;
        if(chunk == 0)
        {
            net::write(sock, net::buffer(data), ec);
            if(ec) std::cerr << "write error: " << ec.message() << std::endl;
        }
        else
        {
            std::size_t off = 0;
            while(off < data.size())
            {
                auto n = std::min(chunk, data.size() - off);
                auto sent = net::write(sock, net::buffer(&data[off], n), ec);
                if(ec)
                {
                    std::cerr << "write error: " << ec.message() << std::endl;
                    break;
                }
                off += sent;
                if(delay_ms) std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
            }
        }

        stop = true;
        sock.shutdown(tcp::socket::shutdown_both, ec);
        sock.close(ec);
        if(reader.joinable()) reader.join();
    }
    catch(std::exception const& e)
    {
        std::cerr << "FATAL: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}

