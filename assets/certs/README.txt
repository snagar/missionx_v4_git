Mission-X v4 - assets/certs  (build 69 fix1)

Optional: put "cacert.pem" here, the Mozilla CA certificate bundle that curl's
authors publish at https://curl.se/ca/cacert.pem (MPL 2.0).

With it, HTTPS requests (the internet METAR from aviationweather.gov) check the
servers against this bundle on every system. Without it, the system's own
certificates are used (Windows / macOS store, Linux /etc/ssl/...).

CMake copies it next to the plugin (assets/certs/cacert.pem) and into the
deployed X-Plane folders. The test app reads it from here too.
