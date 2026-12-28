// 두 모드가 main 에 내놓는 함수.
#pragma once
#include <Arduino.h>

void sensorBegin();
void sensorLoop();
void sensorDraw();
void sensorGoodbye();

void robotBegin();
void robotLoop();
void robotDraw();
void robotGoodbye();
void robotButtonA();        // 다음 허가된 노드로
void robotButtonBLong();    // 하던 액션을 끝냄
