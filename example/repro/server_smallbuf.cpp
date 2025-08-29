// Minimal Beast WebSocket server that enables permessage-deflate and
// reads with a tiny buffer to stress the receive/inflate path.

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
        // Args: [address] [port]
        auto const address = net::ip::make_address(argc > 1 ? argv[1] : "0.0.0.0");
        unsigned short port = static_cast<unsigned short>(argc > 2 ? std::atoi(argv[2]) : 8080);

        net::io_context ioc;
        tcp::acceptor acceptor{ioc, tcp::endpoint{address, port}};
        std::cout << "beast_pmd_server listening on " << address.to_string() << ":" << port << std::endl;

        for(;;)
        {
            tcp::socket socket{ioc};
            acceptor.accept(socket);
            std::cout << "Accepted connection from " << socket.remote_endpoint() << std::endl;

            websocket::stream<tcp::socket> ws{std::move(socket)};

            // Enable permessage-deflate (with context takeover)
            websocket::permessage_deflate pmd;
            pmd.server_enable = true;     // offer PMD in server role
            pmd.client_enable = false;    // irrelevant on server
            pmd.server_no_context_takeover = false; // keep sliding window
            pmd.client_no_context_takeover = false; // keep sliding window
            pmd.server_max_window_bits = 15;        // 32K window
            pmd.client_max_window_bits = 15;
            pmd.msg_size_threshold = 0;  // compress all sizes
            ws.set_option(pmd);

            // Perform HTTP Upgrade
            ws.accept();
            std::cout << "Handshake complete (PMD enabled if negotiated)." << std::endl;

            // Read loop using very small user buffer to force small avail_out
            // and trigger edge-cases around end-of-message inflate.
            std::array<unsigned char, 2> tiny{}; // 1–2 bytes at a time
            for(;;)
            {
                beast::error_code ec;
                // read_some lets us strictly bound avail_out
                std::size_t n = ws.read_some(net::buffer(tiny.data(), 1), ec);
                if(ec)
                {
                    std::cout << "read_some ec=" << ec.message() << std::endl;
                    break;
                }
                // Optionally dump data size to observe flow
                (void)n;
            }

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

