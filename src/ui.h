// 두 모드가 함께 쓰는 화면 조각.
#pragma once
#include <M5Unified.h>

extern M5Canvas canvas;     // 240x135, 다 그린 뒤 한 번에 화면으로 보낸다

// 맨 위 띠: 상태 이름, 기기 ID, 배터리. 그 아래 줄에 Wi-Fi · 브로커 연결 상태.
void uiTopBar(const char* label, uint16_t color);
// B 버튼을 길게 누르는 동안의 진행 막대 (0~1). 1 이 되면 설정 포털이 열린다.
void uiHoldBar(float progress, const char* caption);
