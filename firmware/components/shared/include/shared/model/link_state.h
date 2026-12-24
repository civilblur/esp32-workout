#pragma once
// What a service may do with the Wi-Fi link (design "Failure handling": "No Wi-Fi | link unreachable"):
//   up       connected: requests go
//   joining  the first join after a start (the start-up screen waits for it, up to 30 s), or a short drop while
//            NetworkService still tries: no requests, and nothing about it on screen
//   lost     NetworkService's attempts spent (unreachable; it keeps joining), a first join the start-up screen stopped
//            waiting for, or no network to join: no requests, offline ("Ansluter till Wi-Fi…" while it keeps joining a
//            saved network, else "Inget Wi-Fi")
namespace shared {

enum class LinkState { up, joining, lost };

}  // namespace shared
