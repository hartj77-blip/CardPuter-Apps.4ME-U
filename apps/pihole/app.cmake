# Pi-hole (README.md): network-wide ad blocking. Pi-hole's FTL answers your
# network's DNS as a service; the ZeroShell module is its control panel (on
# over Ethernet or Wi-Fi, pause, today's numbers, the web admin's address and
# password, the blocklists).
zs_app(pihole "Pi-hole" ZS_ICON_NETWORK 0x96060c make_pihole_app ORDER 118
       SOURCES pihole.cpp)
zs_app_test(pihole_status_test SOURCES tests/status_test.cpp)
