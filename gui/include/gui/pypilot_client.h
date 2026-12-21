/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

/**
 * \file
 * Connection to a pypilot autopilot server.
 *
 * pypilot speaks a line protocol over TCP (default port 23322): every line
 * is `name=<json>`. A client subscribes with `watch={"name": period, ...}`
 * and the server then sends each watched value when it changes (at most
 * once per period). Setting a value is the same `name=<json>` line sent
 * the other way.
 *
 * The client runs on the GUI thread with a non-blocking socket, resolves
 * host names on a worker thread, and reconnects on its own.
 */
#ifndef PYPILOT_CLIENT_H_
#define PYPILOT_CLIENT_H_

#include <functional>
#include <map>
#include <string>

#include <wx/event.h>
#include <wx/socket.h>
#include <wx/timer.h>

#include "ocpn-nlohmann/json.hpp"

namespace pypilot {

class Client : public wxEvtHandler {
public:
  static Client& Get();

  /** Read the saved host and start connecting (idempotent). */
  void Start();

  /** Change the server and reconnect; saved to the config. */
  void SetHost(const wxString& host);
  wxString GetHost() const { return m_host; }
  /** True once the user chose a host, so the rail always shows the chip. */
  bool IsConfigured() const { return m_configured; }

  bool IsConnected() const { return m_connected; }
  /** Connected and the autopilot has sent data in the last few seconds. */
  bool HasData() const;

  const nlohmann::json* Value(const std::string& name) const;
  double GetNumber(const std::string& name, double fallback = 0) const;
  bool GetBool(const std::string& name, bool fallback = false) const;
  std::string GetString(const std::string& name,
                     const std::string& fallback = "") const;
  bool IsNumber(const std::string& name) const;

  /** Send `name=<json>` to the server. Ignored when not connected. */
  void Set(const std::string& name, const nlohmann::json& value);

  /** Called on the GUI thread after values change or the link goes up or
   * down. Returns an id for RemoveListener. */
  int AddListener(std::function<void()> fn);
  void RemoveListener(int id);

private:
  Client();
  void Connect();
  void ConnectTo(const wxString& ip);
  void Drop();
  void OnSocket(wxSocketEvent& event);
  void OnRetry(wxTimerEvent&);
  void SendWatch();
  void ReadLines();
  void Notify();

  wxString m_host;
  bool m_configured = false;
  bool m_started = false;
  bool m_connected = false;
  bool m_connecting = false;
  unsigned m_generation = 0;  ///< Invalidates stale DNS results
  wxSocketClient* m_socket = nullptr;
  wxTimer m_retry;
  std::string m_buffer;
  std::map<std::string, nlohmann::json> m_values;
  wxLongLong m_lastData = 0;
  std::map<int, std::function<void()>> m_listeners;
  int m_nextListener = 1;
};

}  // namespace pypilot

#endif  // PYPILOT_CLIENT_H_
