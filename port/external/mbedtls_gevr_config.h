/*
 * GoldenEye VR: additions to Mbed TLS's default configuration for libdatachannel's
 * DTLS (CMakeLists.txt, GEVR_WEBRTC). libdatachannel's Mbed TLS path sets DTLS-SRTP
 * profiles on every DTLS session, media or not, so the feature must exist.
 */
#define MBEDTLS_SSL_DTLS_SRTP
