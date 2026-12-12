#!/bin/sh
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-imu.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -DFREEINK_DEVICE_PICCO=1 \
  -Istubs -I../../../FrontlightManager/test/host/stubs -I../../include -I../../../BoardConfig/include \
  test_qmi8658.cpp ../../src/Imu.cpp -o "$BUILD_DIR/test_qmi8658"
"$BUILD_DIR/test_qmi8658"
