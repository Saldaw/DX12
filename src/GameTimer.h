#pragma once

// Таймер: время между кадрами и общее время работы без учёта пауз.
class GameTimer
{
public:
    GameTimer();

    float TotalTime() const;  // секунды, без пауз
    float DeltaTime() const { return static_cast<float>(m_deltaTime); }

    void Reset();  // перед циклом сообщений
    void Start();  // снять с паузы
    void Stop();   // поставить на паузу
    void Tick();   // каждый кадр

private:
    double m_secondsPerCount = 0.0;
    double m_deltaTime = -1.0;

    long long m_baseTime = 0;
    long long m_pausedTime = 0;
    long long m_stopTime = 0;
    long long m_prevTime = 0;
    long long m_currTime = 0;

    bool m_stopped = false;
};
