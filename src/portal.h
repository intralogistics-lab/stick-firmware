// 설정 포털: 기기가 Wi-Fi(AP)를 띄우고, 접속한 휴대폰·PC 의 브라우저로 설정을 받는다.
#pragma once
#include <Arduino.h>

// 저장하고 다시 켜질 때까지 돌아오지 않는다.
void portalRun();
String portalApName();     // STICK-XXXX
