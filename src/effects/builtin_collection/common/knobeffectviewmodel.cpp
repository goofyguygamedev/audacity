/*
 * Audacity: A Digital Audio Editor
 */
#include "knobeffectviewmodel.h"

#include <QTimer>

#include "framework/global/log.h"

using namespace au::effects;

KnobEffectViewModel::KnobEffectViewModel(QObject* parent, int instanceId)
    : BuiltinEffectModel(parent, instanceId)
{
}

void KnobEffectViewModel::doReload()
{
    m_params.clear();
    m_setters.clear();
    m_keys.clear();

    for (Param& p : makeParams()) {
        QVariantMap item;
        item["key"] = p.key;
        item["title"] = p.title;
        item["unit"] = p.unit;
        item["value"] = p.value;
        item["min"] = p.min;
        item["max"] = p.max;
        item["step"] = p.step;
        if (p.middle > p.min && p.middle < p.max) {
            item["middle"] = p.middle;
        }
        m_params << item;
        m_keys << p.key;
        m_setters.push_back(std::move(p.setter));
    }

    m_choice = makeChoice();
    m_toggle = makeToggle();

    emit paramsChanged();

    float level = 0.0f, value = 0.0f;
    unsigned updates = 0;
    if (!m_pollTimer && readMonitor(level, value, updates)) {
        m_lastUpdates = updates;
        m_pollTimer = new QTimer(this);
        m_pollTimer->setInterval(33);
        connect(m_pollTimer, &QTimer::timeout, this, &KnobEffectViewModel::pollMonitor);
        m_pollTimer->start();
    }
}

void KnobEffectViewModel::pollMonitor()
{
    float level = 0.0f, value = 0.0f;
    unsigned updates = 0;
    if (!readMonitor(level, value, updates)) {
        return;
    }
    if (updates != m_lastUpdates) {
        m_lastUpdates = updates;
        m_idleTicks = 0;
        m_live = true;
        m_liveLevel = level;
        m_liveValue = value;
        m_liveExtra = m_readExtra;
        emit liveChanged();
    } else if (m_live && ++m_idleTicks > 8) {
        // No audio processed for ~0.25 s: playback stopped.
        m_live = false;
        m_liveLevel = 0.0;
        emit liveChanged();
    }
}

QVariantList KnobEffectViewModel::params() const
{
    return m_params;
}

QVariantList KnobEffectViewModel::choices() const
{
    QVariantList list;
    for (int i = 0; i < m_choice.options.size(); ++i) {
        QVariantMap item;
        item["text"] = m_choice.options[i];
        item["value"] = i;
        list << item;
    }
    return list;
}

int KnobEffectViewModel::choice() const
{
    return m_choice.current;
}

QString KnobEffectViewModel::choiceTitle() const
{
    return m_choice.title;
}

QString KnobEffectViewModel::toggleTitle() const
{
    return m_toggle.title;
}

bool KnobEffectViewModel::toggle() const
{
    return m_toggle.on;
}

void KnobEffectViewModel::setParam(const QString& key, double value)
{
    const qsizetype i = m_keys.indexOf(key);
    IF_ASSERT_FAILED(i >= 0 && m_setters[i]) {
        return;
    }
    const Setter& s = m_setters[i];
    applyModifier([&s, value](EffectSettings& settings) {
        s(settings, value);
    });
}

void KnobEffectViewModel::setChoice(int index)
{
    if (!m_choice.setter || index == m_choice.current) {
        return;
    }
    auto setter = m_choice.setter;
    applyModifier([&setter, index](EffectSettings& settings) {
        setter(settings, index);
    });
}

void KnobEffectViewModel::setToggle(bool on)
{
    if (!m_toggle.setter || on == m_toggle.on) {
        return;
    }
    auto setter = m_toggle.setter;
    applyModifier([&setter, on](EffectSettings& settings) {
        setter(settings, on);
    });
}
