# ADR-011 — The development certificate, and a client that does not check it

Accepted on 2026-12-21, with the code that implements it.

## Context

QUIC has no unencrypted mode, so the server needs a TLS certificate even when the client is in the same process. [The MVP](../03-mvp.md), section 4, proposes a self-signed certificate made at start-up and a client that skips validation in the development configuration only, and lists "the development certificate survives" among its risks.

## Decision

- **`Neuron::DevCertificate` makes a self-signed certificate when the server starts.** Its RSA key is created in the current user's software key store under one fixed name, overwritten on every start, because Schannel has to find the private key by name from another process. The key is deleted and the certificate freed when the server stops. The certificate is never added to a certificate store, and is valid for thirty days.
- **The connecting side chooses its trust explicitly**: `ServerTrust::Verify` or `ServerTrust::DevelopmentSkipValidation`. There is no default, so every call site says which.
- **`DevelopmentSkipValidation` is allowed in one place: `VectorDawn`'s start-up, connecting to the server it has just started in its own process, and in tests.** Any other use is a defect.

## What it costs

A client that skips validation will complete a handshake with anyone who answers on that address. On localhost, inside one process, that is another program on the same machine. On a network it would be anyone on the path.

## When it has to go

**Before any build connects to a server it did not start itself.** That is the day the server gets its own executable (ADR-001, ADR-002), and at the latest the first build that leaves the developer's machine. From then on the server presents a certificate issued for its name and the client uses `ServerTrust::Verify`; `DevCertificate` and `DevelopmentSkipValidation` are deleted, not disabled, in the change that does it.

## What it leaves open

Where the real certificate comes from and how it is renewed. That belongs with the server's deployment and is not decided here.
