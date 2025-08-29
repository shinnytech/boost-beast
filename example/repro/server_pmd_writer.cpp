// Beast WebSocket server that negotiates permessage-deflate (with context
// takeover) and proactively sends many compressed messages to a client.
// Used to reproduce client-side receive/inflate issues.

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
    try
    {
        // Args: [address] [port] [messages] [payload_repeat]
        auto const address = net::ip::make_address(argc > 1 ? argv[1] : "0.0.0.0");
        unsigned short port = static_cast<unsigned short>(argc > 2 ? std::atoi(argv[2]) : 8080);
        int messages = argc > 3 ? std::atoi(argv[3]) : 200; // number of messages to send
        int repeat = argc > 4 ? std::atoi(argv[4]) : 256;   // payload repetition to enlarge data

        net::io_context ioc;
        tcp::acceptor acceptor{ioc, tcp::endpoint{address, port}};
        std::cout << "beast_pmd_server_writer listening on " << address.to_string() << ":" << port << std::endl;

        for(;;)
        {
            tcp::socket socket{ioc};
            acceptor.accept(socket);
            std::cout << "Accepted connection from " << socket.remote_endpoint() << std::endl;

            websocket::stream<tcp::socket> ws{std::move(socket)};

            // Enable PMD with context takeover (the default in this tool)
            websocket::permessage_deflate pmd;
            pmd.server_enable = true;
            pmd.client_enable = false;
            pmd.server_no_context_takeover = false; // keep compressor context across messages
            pmd.client_no_context_takeover = false;
            pmd.server_max_window_bits = 15;
            pmd.client_max_window_bits = 15;
            pmd.msg_size_threshold = 0;
            ws.set_option(pmd);

            ws.accept();
            std::cout << "Handshake complete. PMD offered:"
                      << " server_enable=1 client_enable=0"
                      << " server_no_context_takeover=0 client_no_context_takeover=0"
                      << " win_bits(server/client)=15/15\n";
            std::cout << "Sending " << messages << " messages..." << std::endl;

            ws.text(true);
            std::string base = "The quick brown fox jumps over the lazy dog. ";
            std::string payload;
            payload.reserve(base.size() * repeat);
            for(int i = 0; i < repeat; ++i) payload += base;

            // Send many messages to exercise context takeover
            std::size_t total_uncompressed = 0;
            std::size_t total_wire = 0;
            int sent_count = 0;
            for(int i = 0; i < messages; ++i)
            {
                std::string msg = "[" + std::to_string(i) + "] " + payload;
                beast::error_code ec;
                auto before = msg.size();
                auto wrote = ws.write(net::buffer(msg), ec); // compressed if PMD negotiated
                if(ec)
                {
                    std::cout << "write error: " << ec.message() << std::endl;
                    break;
                }
                ++sent_count;
                total_uncompressed += before;
                total_wire += wrote;
                if((i % 10) == 0)
                {
                    std::cout << "sent msg#" << i
                              << " uncompressed=" << before
                              << " wire=" << wrote << std::endl;
                }
            }

            std::cout << "Summary: messages_sent=" << sent_count
                      << " total_uncompressed=" << total_uncompressed
                      << " total_wire=" << total_wire;
            if(total_uncompressed)
            {
                double ratio = static_cast<double>(total_wire) / static_cast<double>(total_uncompressed);
                std::cout << " wire/uncompressed=" << ratio;
            }
            std::cout << std::endl;

            beast::error_code ec;
            ws.close(websocket::close_code::normal, ec);
        }
    }
    catch(std::exception const& e)
    {
        std::cerr << "FATAL: " << e.what() << std::endl;
        return 1;
    }
}
