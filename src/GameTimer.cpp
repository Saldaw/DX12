#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "GameTimer.h"

GameTimer::GameTimer()
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    m_secondsPerCount = 1.0 / static_cast<double>(f.QuadPart);
}

static long long Now()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

float GameTimer::TotalTime() const
{
    // Если остановлены - не считаем время после mStopTime, а также все прошлые паузы
    if (m_stopped)
        return static_cast<float>(((m_stopTime - m_pausedTime) - m_baseTime) * m_secondsPerCount);
    return static_cast<float>(((m_currTime - m_pausedTime) - m_baseTime) * m_secondsPerCount);
}

void GameTimer::Reset()
{
    long long t = Now();
    m_baseTime = t;
    m_prevTime = t;
    m_currTime = t;
    m_stopTime = 0;
    m_pausedTime = 0;
    m_stopped = false;
}

void GameTimer::Start()
{
    long long t = Now();
    if (m_stopped)
    {
        m_pausedTime += (t - m_stopTime);
        m_prevTime = t;
        m_stopTime = 0;
        m_stopped = false;
    }
}

void GameTimer::Stop()
{
    if (!m_stopped)
    {
        m_stopTime = Now();
        m_stopped = true;
    }
}

void GameTimer::Tick()
{
    if (m_stopped)
    {
        m_deltaTime = 0.0;
        return;
    }
    m_currTime = Now();
    m_deltaTime = (m_currTime - m_prevTime) * m_secondsPerCount;
    m_prevTime = m_currTime;
    if (m_deltaTime < 0.0) m_deltaTime = 0.0;
}
