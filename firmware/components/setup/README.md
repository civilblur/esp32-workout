# setup

First-run setup screens: the Wi-Fi list, password and "can't use this network" pages (`include/setup/setup_views.h`). The order is
`app/model/setup_flow`; `app/src/ui/setup_controller` wires both to the network service. Home Assistant and server
setup come later.
