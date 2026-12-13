#include "feed/tls.hpp"

#include <boost/system/system_error.hpp>

#include <stdexcept>

namespace fauxchange::feed {

namespace ssl = boost::asio::ssl;

ssl::context make_tls_client_context(const std::string& ca_file) {
  ssl::context context(ssl::context::tls_client);
  context.set_options(ssl::context::default_workarounds | ssl::context::no_sslv2 |
                      ssl::context::no_sslv3 | ssl::context::no_tlsv1 | ssl::context::no_tlsv1_1);
  context.set_verify_mode(ssl::verify_peer);

  try {
    if (ca_file.empty()) {
      context.set_default_verify_paths();
    } else {
      context.load_verify_file(ca_file);
    }
  } catch (const boost::system::system_error& error) {
    throw std::runtime_error(
        ca_file.empty() ? "cannot load the system trust store: " + error.code().message()
                        : "cannot load CA file " + ca_file + ": " + error.code().message());
  }
  return context;
}

}  // namespace fauxchange::feed
