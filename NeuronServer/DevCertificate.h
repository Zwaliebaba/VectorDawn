#pragma once

#include <memory>

namespace Neuron
{

struct DevCertificateState;

/// A self-signed certificate for the development server, made at start-up and gone at shutdown (ADR-011).
/// QUIC has no unencrypted mode, so even a server on localhost needs one. Nothing vouches for it: a client
/// can only connect by not checking, which is why it must never serve anything beyond the developer's machine.
class DevCertificate
{
public:
  /// Null when Windows would not create the key or the certificate.
  [[nodiscard]] static std::unique_ptr<DevCertificate> Create();

  explicit DevCertificate(std::unique_ptr<DevCertificateState> _state) noexcept;
  DevCertificate(const DevCertificate&) = delete;
  DevCertificate& operator=(const DevCertificate&) = delete;
  ~DevCertificate();

  /// The certificate as Windows holds it, a `PCCERT_CONTEXT`, for the listener to hand to MsQuic.
  [[nodiscard]] const void* Context() const noexcept;

private:
  std::unique_ptr<DevCertificateState> m_state;
};

} // namespace Neuron
