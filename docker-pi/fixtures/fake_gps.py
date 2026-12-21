#!/usr/bin/env python3
"""Simulated GPS: NMEA 0183 RMC/GGA/GSV over UDP to localhost:10110.

The boat starts near "Red Buoy 4" of the Harbour run fixture route and
sails towards "North Point" (course 072, 6 kn), so a test run has a fix,
satellites, SOG/COG and an active-leg cross-track to show.
"""
import math
import socket
import time

LAT, LON = -2.05, -7.95  # just off Red Buoy 4
COG, SOG = 72.0, 6.0      # degrees true, knots
SATS = 9


def checksum(body):
    c = 0
    for ch in body:
        c ^= ord(ch)
    return "%02X" % c


def sentence(body):
    return "$%s*%s\r\n" % (body, checksum(body))


def latlon(lat, lon):
    la, lo = abs(lat), abs(lon)
    return ("%02d%07.4f" % (int(la), (la - int(la)) * 60), "S" if lat < 0 else "N",
            "%03d%07.4f" % (int(lo), (lo - int(lo)) * 60), "W" if lon < 0 else "E")


def main():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    lat, lon = LAT, LON
    while True:
        t = time.gmtime()
        hms = time.strftime("%H%M%S.00", t)
        dmy = time.strftime("%d%m%y", t)
        la, ns, lo, ew = latlon(lat, lon)
        out = [
            sentence("GPRMC,%s,A,%s,%s,%s,%s,%.1f,%.1f,%s,,,A" %
                     (hms, la, ns, lo, ew, SOG, COG, dmy)),
            sentence("GPGGA,%s,%s,%s,%s,%s,1,%02d,0.9,3.0,M,0.0,M,," %
                     (hms, la, ns, lo, ew, SATS)),
            sentence("GPGSV,1,1,%02d" % SATS),
        ]
        for s in out:
            sock.sendto(s.encode(), ("127.0.0.1", 10110))
        # Advance one second along the course.
        d = SOG / 3600.0 / 60.0  # degrees of latitude per second
        lat += d * math.cos(math.radians(COG))
        lon += d * math.sin(math.radians(COG)) / math.cos(math.radians(lat))
        time.sleep(1)


if __name__ == "__main__":
    main()
