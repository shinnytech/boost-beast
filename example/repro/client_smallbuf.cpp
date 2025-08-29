// Beast WebSocket client that enables permessage-deflate and reads using a
// very small buffer (1 byte) to stress the receive/decompression path.

#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/asio.hpp>
#include <iostream>

namespace net = boost::asio;
namespace beast = boost::beast;
namespace websocket = beast::websocket;
using tcp = net::ip::tcp;

int main(int argc, char** argv)
{
    if(argc < 3)
    {
        std::cerr << "Usage: beast_pmd_client_smallbuf <host> <port> [target] [buf_bytes]\n";
        return 64;
    }
    std::string host = argv[1];
    std::string port = argv[2];
    std::string target = argc > 3 ? argv[3] : "/";
    std::size_t buf_bytes = argc > 4 ? static_cast<std::size_t>(std::stoul(argv[4])) : 1;

    try
    {
        net::io_context ioc;
        tcp::resolver res{ioc};
        tcp::socket sock{ioc};
        auto results = res.resolve(host, port);
        net::connect(sock, results);
        sock.set_option(tcp::no_delay(true));

        websocket::stream<tcp::socket> ws{std::move(sock)};

        // Enable PMD in client role (offer extension), with context takeover
        websocket::permessage_deflate pmd;
        pmd.client_enable = true;          // offer PMD from client
        pmd.server_enable = false;         // irrelevant on client
        pmd.server_no_context_takeover = false;
        pmd.client_no_context_takeover = false;
        pmd.server_max_window_bits = 15;
        pmd.client_max_window_bits = 15;
        pmd.msg_size_threshold = 0;
        ws.set_option(pmd);

        // Upgrade
        ws.handshake(host, target);
        std::cout << "Handshake complete. PMD offered:"
                  << " client_enable=1 server_enable=0"
                  << " client_no_context_takeover=0 server_no_context_takeover=0"
                  << " win_bits(client/server)=15/15\n";
        std::cout << "Reading with tiny buffer of " << buf_bytes << " bytes..." << std::endl;

        // Log control frames
        ws.control_callback([](websocket::frame_type ft, beast::string_view sv){
            char const* name = ft==websocket::frame_type::ping?"PING":(ft==websocket::frame_type::pong?"PONG":"CLOSE");
            std::cout << "[ctrl] " << name << " len=" << sv.size() << std::endl;
        });

        // Small buffer to constrain avail_out (1 byte)
        std::vector<unsigned char> tiny(buf_bytes?buf_bytes:1);
        std::size_t total_bytes = 0;
        std::size_t read_calls = 0;
        std::size_t messages_done = 0;
        for(;;)
        {
            beast::error_code ec;
            auto n = ws.read_some(net::buffer(tiny.data(), tiny.size()), ec);
            if(ec)
            {
                std::cout << "read_some ec=" << ec.message() << " (after "
                          << read_calls << " calls, " << total_bytes << " bytes, messages_done="
                          << messages_done << ")" << std::endl;
                break;
            }
            ++read_calls;
            total_bytes += n;
            if(ws.is_message_done())
            {
                ++messages_done;
                std::cout << "[message done] count=" << messages_done
                          << " total_bytes=" << total_bytes
                          << " type=" << (ws.got_binary()?"binary":"text")
                          << std::endl;
            }
        }

        beast::error_code ec;
        ws.close(websocket::close_code::normal, ec);
        std::cout << "Summary: read_calls=" << read_calls
                  << " total_bytes=" << total_bytes
                  << " messages_done=" << messages_done << std::endl;
    }
    catch(std::exception const& e)
    {
        std::cerr << "FATAL: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
