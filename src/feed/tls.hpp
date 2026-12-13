#pragma once

// TLS setup shared by the WebSocket and REST clients. Both always verify the server: the
// certificate chain against a trust store, and the certificate's names against the host
// being connected to.

#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/system/system_error.hpp>
#include <openssl/ssl.h>

#include <string>

namespace fauxchange::feed {

/// A client context that requires a valid certificate chain and TLS 1.2 or newer. Trust comes
/// from `ca_file` (PEM) when it is not empty, otherwise from the system trust store. Throws
/// std::runtime_error if `ca_file` cannot be loaded.
[[nodiscard]] boost::asio::ssl::context make_tls_client_context(const std::string& ca_file);

/// Prepares one connection for `host`: sends the name in the handshake (SNI) and requires the
/// server's certificate to be valid for it. Call before the TLS handshake.
template <class NextLayer>
void prepare_tls_for_host(boost::asio::ssl::stream<NextLayer>& stream, const std::string& host) {
  if (SSL_set_tlsext_host_name(stream.native_handle(), host.c_str()) != 1) {
    throw boost::system::system_error(boost::asio::error::invalid_argument,
                                      "cannot set the TLS server name");
  }
  stream.set_verify_callback(boost::asio::ssl::host_name_verification(host));
}

}  // namespace fauxchange::feed
