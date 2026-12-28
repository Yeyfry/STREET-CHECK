#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Tone.h"

/*  Perfiles acústicos. Cada equipo se describe por su física (respuesta del altavoz, resonancias, cruce entre
    canales, reflexiones y caída del lugar) y con eso se sintetiza una respuesta al impulso estéreo real de 4
    caminos, a la frecuencia de muestreo de la sesión. Todo ocurre fuera del hilo de audio.                      */
namespace street
{
enum Device { studio, car, phone, tv, china, laptop, club };

/** Parte no lineal del altavoz y del ambiente: la usa el hilo de audio. */
struct DriverModel
{
    float lowHz, lowMax;            // el cono no puede moverse más de esto por debajo de lowHz
    float limitDb, ratio;           // protección / amplificador pequeño
    float levelDb;                  // nivel real frente al estudio (con AUTO-GAIN apagado)
    float noiseCutHz, noiseLow;     // cómo colorea el lugar el ruido ambiente
};
const DriverModel& driver (int device) noexcept;
const char* deviceName (int device) noexcept;       // botones
const char* deviceScreenName (int device) noexcept; // etiqueta de la pantalla

struct ImpulseSet
{
    juce::AudioBuffer<float> fromLeft, fromRight;   // canal 0 = hacia el oído izquierdo, 1 = derecho
    double sampleRate = 48000;
    Curve response {};                              // respuesta media en dB, para dibujar
};
using ImpulsePtr = std::shared_ptr<const ImpulseSet>;

ImpulsePtr synthesise (int device, double sampleRate);
/** IR del usuario (.wav/.aif), igualada en volumen. Devuelve nullptr si el archivo no sirve. */
ImpulsePtr loadImpulse (const juce::File&);
ImpulsePtr resample (ImpulsePtr, double sampleRate);

/** Las IR se calculan una vez y se comparten entre todas las instancias del plugin. */
class ImpulseBank
{
public:
    ImpulsePtr get (int device, double sampleRate);
private:
    juce::CriticalSection lock;
    std::map<std::pair<int, int>, ImpulsePtr> cache;
};
} // namespace street
