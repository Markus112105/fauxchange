#include "feed/support/tls_test_server.hpp"

#include <boost/asio/as_tuple.hpp>
#include <boost/asio/buffer.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/http/field.hpp>
#include <boost/beast/http/message.hpp>
#include <boost/beast/http/read.hpp>
#include <boost/beast/http/string_body.hpp>
#include <boost/beast/http/write.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <atomic>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace fauxchange::feed::test {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
namespace ssl = boost::asio::ssl;
using tcp = asio::ip::tcp;

namespace {

void require(bool ok, const char* what) {
  if (!ok) throw std::runtime_error(std::string("test certificate: ") + what + " failed");
}

struct KeyDeleter {
  void operator()(EVP_PKEY* key) const { EVP_PKEY_free(key); }
};
struct CertDeleter {
  void operator()(X509* cert) const { X509_free(cert); }
};
struct BioDeleter {
  void operator()(BIO* bio) const { BIO_free(bio); }
};

void add_extension(X509* cert, int nid, const char* value) {
  X509V3_CTX context;
  X509V3_set_ctx_nodb(&context);
  X509V3_set_ctx(&context, cert, cert, nullptr, nullptr, 0);
  X509_EXTENSION* extension = X509V3_EXT_conf_nid(nullptr, &context, nid, value);
  require(extension != nullptr, "X509V3_EXT_conf_nid");
  const int added = X509_add_ext(cert, extension, -1);
  X509_EXTENSION_free(extension);
  require(added == 1, "X509_add_ext");
}

std::string drain(BIO* bio) {
  char* data = nullptr;
  const long size = BIO_get_mem_data(bio, &data);
  return std::string(data, static_cast<std::size_t>(size));
}

}  // namespace

TestCertificate make_test_certificate(const std::string& alt_names) {
  const std::unique_ptr<EVP_PKEY, KeyDeleter> key(EVP_EC_gen("P-256"));
  require(key != nullptr, "EVP_EC_gen");
  const std::unique_ptr<X509, CertDeleter> cert(X509_new());
  require(cert != nullptr, "X509_new");

  require(X509_set_version(cert.get(), 2) == 1, "X509_set_version");  // 2 means X.509 v3
  require(ASN1_INTEGER_set(X509_get_serialNumber(cert.get()), 1) == 1, "ASN1_INTEGER_set");
  require(X509_gmtime_adj(X509_getm_notBefore(cert.get()), -3600) != nullptr, "notBefore");
  require(X509_gmtime_adj(X509_getm_notAfter(cert.get()), 24 * 3600) != nullptr, "notAfter");
  require(X509_set_pubkey(cert.get(), key.get()) == 1, "X509_set_pubkey");

  // Self-signed: the subject is also the issuer.
  X509_NAME* name = X509_NAME_new();
  require(name != nullptr, "X509_NAME_new");
  const unsigned char common_name[] = "localhost";
  const bool named =
      X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, common_name, -1, -1, 0) == 1 &&
      X509_set_subject_name(cert.get(), name) == 1 && X509_set_issuer_name(cert.get(), name) == 1;
  X509_NAME_free(name);
  require(named, "setting the certificate name");

  add_extension(cert.get(), NID_subject_alt_name, alt_names.c_str());
  add_extension(cert.get(), NID_basic_constraints, "critical,CA:TRUE");
  require(X509_sign(cert.get(), key.get(), EVP_sha256()) > 0, "X509_sign");

  TestCertificate result;
  {
    const std::unique_ptr<BIO, BioDeleter> bio(BIO_new(BIO_s_mem()));
    require(bio != nullptr && PEM_write_bio_X509(bio.get(), cert.get()) == 1, "PEM_write_bio_X509");
    result.certificate_pem = drain(bio.get());
  }
  {
    const std::unique_ptr<BIO, BioDeleter> bio(BIO_new(BIO_s_mem()));
    require(bio != nullptr && PEM_write_bio_PrivateKey(bio.get(), key.get(), nullptr, nullptr, 0,
                                                       nullptr, nullptr) == 1,
            "PEM_write_bio_PrivateKey");
    result.private_key_pem = drain(bio.get());
  }
  return result;
}

TempFile::TempFile(std::string_view contents) {
  static std::atomic<unsigned> counter{0};
  const auto name = "fauxchange-test-" +
                    std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + "-" +
                    std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                    "-" + std::to_string(counter++) + ".tmp";
  path_ = (std::filesystem::temp_directory_path() / name).string();
  std::ofstream file(path_, std::ios::binary | std::ios::trunc);
  file << contents;
  if (!file) throw std::runtime_error("cannot write temp file " + path_);
}

TempFile::~TempFile() {
  std::error_code ignored;
  std::filesystem::remove(path_, ignored);
}

bool wait_until(const std::function<bool()>& condition, std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!condition()) {
    if (std::chrono::steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return true;
}

std::uint16_t unused_port() {
  asio::io_context io;
  tcp::acceptor acceptor(io, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0));
  return acceptor.local_endpoint().port();
  // The acceptor closes here, so connecting to the port is refused.
}

TlsTestServer::TlsTestServer(HttpHandler handler)
    : TlsTestServer(std::move(handler), nullptr, make_test_certificate()) {}

TlsTestServer::TlsTestServer(WsScript script)
    : TlsTestServer(nullptr, std::move(script), make_test_certificate()) {}

TlsTestServer::TlsTestServer(HttpHandler handler, TestCertificate certificate)
    : TlsTestServer(std::move(handler), nullptr, std::move(certificate)) {}

TlsTestServer::TlsTestServer(WsScript script, TestCertificate certificate)
    : TlsTestServer(nullptr, std::move(script), std::move(certificate)) {}

TlsTestServer::TlsTestServer(HttpHandler handler, WsScript script, TestCertificate certificate)
    : certificate_(std::move(certificate)),
      ca_file_(certificate_.certificate_pem),
      handler_(std::move(handler)),
      script_(std::move(script)),
      tls_(ssl::context::tls_server),
      acceptor_(io_, tcp::endpoint(asio::ip::make_address("127.0.0.1"), 0)) {
  tls_.use_certificate(asio::buffer(certificate_.certificate_pem), ssl::context::pem);
  tls_.use_private_key(asio::buffer(certificate_.private_key_pem), ssl::context::pem);
  port_ = acceptor_.local_endpoint().port();
  asio::co_spawn(io_, accept_loop(), asio::detached);
  thread_ = std::thread([this] { io_.run(); });
}

TlsTestServer::~TlsTestServer() {
  io_.stop();
  thread_.join();
}

std::vector<SeenRequest> TlsTestServer::requests() const {
  const std::lock_guard lock(mutex_);
  return requests_;
}

void TlsTestServer::remember(SeenRequest request) {
  const std::lock_guard lock(mutex_);
  requests_.push_back(std::move(request));
}

asio::awaitable<void> TlsTestServer::accept_loop() {
  std::size_t connection = 0;
  for (;;) {
    auto [error, socket] = co_await acceptor_.async_accept(asio::as_tuple(asio::use_awaitable));
    if (error) co_return;
    ++connection;
    if (handler_) {
      asio::co_spawn(io_, http_session(std::move(socket)), asio::detached);
    } else {
      asio::co_spawn(io_, ws_session(std::move(socket), connection), asio::detached);
    }
  }
}

// Sessions swallow every error: a client that rejects the certificate or hangs up early is
// an expected part of several tests.
asio::awaitable<void> TlsTestServer::http_session(tcp::socket socket) {
  try {
    ssl::stream<beast::tcp_stream> stream(std::move(socket), tls_);
    co_await stream.async_handshake(ssl::stream_base::server, asio::use_awaitable);

    beast::flat_buffer buffer;
    http::request<http::string_body> request;
    co_await http::async_read(stream, buffer, request, asio::use_awaitable);
    const std::string target(request.target());
    remember(SeenRequest{target, std::string(request[http::field::user_agent])});

    const TestHttpResponse reply = handler_(target);
    if (reply.delay.count() > 0) {
      asio::steady_timer timer(io_, reply.delay);
      co_await timer.async_wait(asio::use_awaitable);
    }

    http::response<http::string_body> response{static_cast<http::status>(reply.status), 11};
    response.set(http::field::content_type, "application/json;charset=UTF-8");
    for (const auto& [name, value] : reply.headers)
      response.set(name, value);
    response.body() = reply.body;
    response.keep_alive(false);
    response.prepare_payload();
    co_await http::async_write(stream, response, asio::use_awaitable);

    boost::system::error_code ignored;
    co_await stream.async_shutdown(asio::redirect_error(asio::use_awaitable, ignored));
  } catch (const std::exception&) {
  }
}

asio::awaitable<void> TlsTestServer::ws_session(tcp::socket socket, std::size_t connection) {
  try {
    WsStream stream(std::move(socket), tls_);
    co_await stream.next_layer().async_handshake(ssl::stream_base::server, asio::use_awaitable);

    // Read the upgrade request by hand, to see the target the client asked for.
    beast::flat_buffer buffer;
    http::request<http::string_body> upgrade;
    co_await http::async_read(stream.next_layer(), buffer, upgrade, asio::use_awaitable);
    const std::string target(upgrade.target());
    remember(SeenRequest{target, std::string(upgrade[http::field::user_agent])});

    co_await stream.async_accept(upgrade, asio::use_awaitable);
    co_await script_(stream, target, connection);
  } catch (const std::exception&) {
  }
}

}  // namespace fauxchange::feed::test
