#!/usr/bin/env bash
# Generates a self-signed TLS certificate and private key with Subject Alternative Names
# (required by modern TLS hostname/IP verification) under Certificates/.
#
# Usage:
#   ./scripts/generate_certs.sh [DNS_NAME] [IP_ADDRESS]
# Example:
#   ./scripts/generate_certs.sh localhost 127.0.0.1
set -euo pipefail

DNS_NAME="${1:-localhost}"
IP_ADDR="${2:-127.0.0.1}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CERT_DIR="${SCRIPT_DIR}/../Certificates"

mkdir -p "${CERT_DIR}"
umask 077

openssl req -x509 -newkey rsa:2048 -sha256 -days 365 -nodes \
    -keyout "${CERT_DIR}/server.key" \
    -out "${CERT_DIR}/server.crt" \
    -subj "/CN=${DNS_NAME}" \
    -addext "subjectAltName=DNS:${DNS_NAME},IP:${IP_ADDR}" \
    -addext "basicConstraints=critical,CA:TRUE,pathlen:0" \
    -addext "keyUsage=critical,digitalSignature,keyEncipherment,keyCertSign" \
    -addext "extendedKeyUsage=serverAuth"

chmod 600 "${CERT_DIR}/server.key"
chmod 644 "${CERT_DIR}/server.crt"

echo "Generated TLS certificate and key in ${CERT_DIR}:"
echo "  Certificate: ${CERT_DIR}/server.crt (SAN: DNS:${DNS_NAME}, IP:${IP_ADDR})"
echo "  Private key: ${CERT_DIR}/server.key (mode 600)"
