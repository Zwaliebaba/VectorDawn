#include "pch.h"

#include "DevCertificate.h"

#include "WindowsHeaders.h"

#include <wincrypt.h>
#include <ncrypt.h>

#include <utility>
#include <vector>

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "ncrypt.lib")

namespace Neuron
{

struct DevCertificateState
{
  NCRYPT_PROV_HANDLE provider = 0;
  NCRYPT_KEY_HANDLE key = 0;
  PCCERT_CONTEXT context = nullptr;
};

namespace
{

// Schannel finds the private key by this name, in the current user's key store. One name, overwritten on
// every start, so a crash leaves at most one stale key behind and the next start replaces it.
constexpr wchar_t KEY_NAME[] = L"VectorDawn development server key";
constexpr wchar_t SUBJECT[] = L"CN=localhost";
constexpr DWORD KEY_BITS = 2048;
constexpr int VALID_DAYS = 30;

void Release(DevCertificateState& _state) noexcept
{
  if (_state.context != nullptr)
  {
    CertFreeCertificateContext(_state.context);
    _state.context = nullptr;
  }
  if (_state.key != 0)
  {
    // Deleting a persisted key also frees its handle.
    NCryptDeleteKey(_state.key, NCRYPT_SILENT_FLAG);
    _state.key = 0;
  }
  if (_state.provider != 0)
  {
    NCryptFreeObject(_state.provider);
    _state.provider = 0;
  }
}

[[nodiscard]] bool CreateKey(DevCertificateState& _state) noexcept
{
  if (FAILED(NCryptOpenStorageProvider(&_state.provider, MS_KEY_STORAGE_PROVIDER, 0)))
  {
    return false;
  }
  if (FAILED(NCryptCreatePersistedKey(_state.provider, &_state.key, NCRYPT_RSA_ALGORITHM, KEY_NAME, 0, NCRYPT_OVERWRITE_KEY_FLAG)))
  {
    _state.key = 0;
    return false;
  }
  DWORD keyBits = KEY_BITS;
  DWORD keyUsage = NCRYPT_ALLOW_SIGNING_FLAG;
  return !FAILED(NCryptSetProperty(_state.key, NCRYPT_LENGTH_PROPERTY, reinterpret_cast<PBYTE>(&keyBits), sizeof(keyBits), 0)) &&
         !FAILED(NCryptSetProperty(_state.key, NCRYPT_KEY_USAGE_PROPERTY, reinterpret_cast<PBYTE>(&keyUsage), sizeof(keyUsage), 0)) &&
         !FAILED(NCryptFinalizeKey(_state.key, NCRYPT_SILENT_FLAG));
}

[[nodiscard]] bool CreateCertificate(DevCertificateState& _state)
{
  DWORD subjectBytes = 0;
  if (CertStrToNameW(X509_ASN_ENCODING, SUBJECT, CERT_X500_NAME_STR, nullptr, nullptr, &subjectBytes, nullptr) == FALSE)
  {
    return false;
  }
  std::vector<BYTE> subject(subjectBytes);
  if (CertStrToNameW(X509_ASN_ENCODING, SUBJECT, CERT_X500_NAME_STR, nullptr, subject.data(), &subjectBytes, nullptr) == FALSE)
  {
    return false;
  }
  CERT_NAME_BLOB subjectBlob{subjectBytes, subject.data()};

  // The key's name is what lets Schannel, in another process, find the private half again.
  std::vector<wchar_t> keyName(std::begin(KEY_NAME), std::end(KEY_NAME));
  std::vector<wchar_t> providerName(std::begin(MS_KEY_STORAGE_PROVIDER), std::end(MS_KEY_STORAGE_PROVIDER));
  CRYPT_KEY_PROV_INFO keyInfo{};
  keyInfo.pwszContainerName = keyName.data();
  keyInfo.pwszProvName = providerName.data();
  keyInfo.dwProvType = 0;
  keyInfo.dwFlags = NCRYPT_SILENT_FLAG;
  keyInfo.dwKeySpec = AT_KEYEXCHANGE;

  std::vector<char> algorithmName(std::begin(szOID_RSA_SHA256RSA), std::end(szOID_RSA_SHA256RSA));
  CRYPT_ALGORITHM_IDENTIFIER algorithm{};
  algorithm.pszObjId = algorithmName.data();

  SYSTEMTIME from{};
  GetSystemTime(&from);
  FILETIME fromFile{};
  SYSTEMTIME until{};
  if (SystemTimeToFileTime(&from, &fromFile) == FALSE)
  {
    return false;
  }
  ULARGE_INTEGER untilTicks{};
  untilTicks.LowPart = fromFile.dwLowDateTime;
  untilTicks.HighPart = fromFile.dwHighDateTime;
  untilTicks.QuadPart += static_cast<ULONGLONG>(VALID_DAYS) * 24ULL * 60ULL * 60ULL * 10000000ULL;
  FILETIME untilFile{untilTicks.LowPart, untilTicks.HighPart};
  if (FileTimeToSystemTime(&untilFile, &until) == FALSE)
  {
    return false;
  }

  _state.context = CertCreateSelfSignCertificate(_state.key, &subjectBlob, 0, &keyInfo, &algorithm, &from, &until, nullptr);
  return _state.context != nullptr;
}

} // namespace

std::unique_ptr<DevCertificate> DevCertificate::Create()
{
  auto state = std::make_unique<DevCertificateState>();
  if (!CreateKey(*state) || !CreateCertificate(*state))
  {
    Release(*state);
    return nullptr;
  }
  return std::make_unique<DevCertificate>(std::move(state));
}

DevCertificate::DevCertificate(std::unique_ptr<DevCertificateState> _state) noexcept
  : m_state(std::move(_state))
{
}

DevCertificate::~DevCertificate()
{
  Release(*m_state);
}

const void* DevCertificate::Context() const noexcept
{
  return m_state->context;
}

} // namespace Neuron
