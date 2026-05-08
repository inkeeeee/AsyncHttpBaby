#include "headers.h"

#include <boost/asio.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_service.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/read_until.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/asio/write.hpp>

#include <array>
#include <cstdlib>
#include <format>
#include <iostream>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using boost::asio::async_connect;
using boost::asio::async_read;
using boost::asio::async_read_until;
using boost::asio::async_write;
using boost::asio::awaitable;
using boost::asio::buffer;
using boost::asio::co_spawn;
using boost::asio::detached;
using boost::asio::dynamic_buffer;
using boost::asio::io_service;
using boost::asio::transfer_at_least;
using boost::asio::use_awaitable;
using boost::asio::ip::tcp;
using boost::system::error_code;

constexpr std::string_view delimiter = "\r\n\r\n";
constexpr size_t chunk_size = 8192;

awaitable<void> session(tcp::socket client_socket, io_service &io_service) {
    tcp::socket server_socket(io_service);

    try {
        std::string client_request;
        co_await async_read_until(client_socket, dynamic_buffer(client_request), delimiter, use_awaitable);

        const auto [host, port] = findHostPort(client_request);
        if (host.empty()) {
            throw std::runtime_error(std::format("HTTP request does not contain Host header, request size: {} bytes",
                                                 client_request.size()));
        }

        tcp::resolver resolver(io_service);
        const auto endpoints = co_await resolver.async_resolve(host, port, use_awaitable);
        co_await async_connect(server_socket, endpoints, use_awaitable);

        co_await async_write(server_socket, buffer(client_request), use_awaitable);

        std::string server_response;
        co_await async_read_until(server_socket, dynamic_buffer(server_response), delimiter, use_awaitable);

        const size_t header_end = server_response.find(delimiter);
        if (header_end == std::string::npos) {
            throw std::runtime_error("HTTP response headers are malformed");
        }

        const size_t body_start = header_end + delimiter.size();
        const std::optional<size_t> content_length = findContentLength(server_response);

        co_await async_write(client_socket, buffer(server_response), use_awaitable);

        std::array<char, chunk_size> chunk{};

        if (content_length.has_value()) {
            size_t body_bytes_sent = server_response.size() - body_start;

            while (body_bytes_sent < *content_length) {
                const size_t bytes_left = *content_length - body_bytes_sent;
                const size_t bytes_to_read = std::min(chunk.size(), bytes_left);

                const size_t bytes_read = co_await async_read(server_socket, buffer(chunk.data(), bytes_to_read),
                                                              transfer_at_least(1), use_awaitable);

                co_await async_write(client_socket, buffer(chunk.data(), bytes_read), use_awaitable);
                body_bytes_sent += bytes_read;
            }
        } else {
            for (;;) {
                error_code ec;
                const size_t bytes_read = co_await server_socket.async_read_some(
                    buffer(chunk), boost::asio::redirect_error(use_awaitable, ec));

                if (ec == boost::asio::error::eof) {
                    break;
                }

                if (ec) {
                    throw boost::system::system_error(ec);
                }

                co_await async_write(client_socket, buffer(chunk.data(), bytes_read), use_awaitable);
            }
        }
    } catch (const std::exception &e) {
        std::println(std::cerr, "session error: {}", e.what());
    }

    error_code ignored_ec;
    client_socket.shutdown(tcp::socket::shutdown_both, ignored_ec);
    client_socket.close(ignored_ec);
    server_socket.shutdown(tcp::socket::shutdown_both, ignored_ec);
    server_socket.close(ignored_ec);
}

class Server {
  public:
    Server(io_service &io_service, short port)
        : io_service_(io_service), acceptor_(io_service, tcp::endpoint(tcp::v4(), port)) {
        do_accept();
    }

  private:
    void do_accept() {
        acceptor_.async_accept(
            [this](error_code ec, tcp::socket client_socket) { on_accept(ec, std::move(client_socket)); });
    }

    void on_accept(error_code ec, tcp::socket client_socket) {
        if (!ec) {
            co_spawn(io_service_, session(std::move(client_socket), io_service_), detached);
        } else {
            std::println(std::cerr, "accept error: {}", ec.message());
        }

        do_accept();
    }

    io_service &io_service_;
    tcp::acceptor acceptor_;
};

int main(int argc, char *argv[]) {
    try {
        if (argc != 2) {
            std::cerr << "Usage: proxy_server";
            std::cerr << " <listen_port>\n";
            return 1;
        }

        io_service io_service(1);
        Server server(io_service, std::atoi(argv[1]));
        io_service.run();
    } catch (const std::exception &e) {
        std::cerr << "Exception: " << e.what() << std::endl;
    }
}
