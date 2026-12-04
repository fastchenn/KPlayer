package dev.davplayer.app.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import dev.davplayer.playback.api.PlaybackPhase
import dev.davplayer.playback.api.PlayerEngine

/** A temporary override: every way of ending a press must restore the selected speed. */
internal class HoldToDoubleSpeed(private val engine: PlayerEngine) {
    var active by mutableStateOf(false)
        private set
    private var previousSpeed: Float? = null
    private var mediaId: String? = null

    fun start(selectedSpeed: Float? = null) {
        val state = engine.state.value
        if (active || !engine.capabilities.speed ||
            state.phase !in setOf(PlaybackPhase.PLAYING, PlaybackPhase.BUFFERING)
        ) return
        mediaId = state.mediaId
        previousSpeed = selectedSpeed ?: state.speed
        active = true
        if (previousSpeed != 2f) engine.setSpeed(2f)
    }

    fun stop() {
        val speed = previousSpeed ?: return
        previousSpeed = null
        active = false
        if (speed != 2f && engine.state.value.mediaId == mediaId) engine.setSpeed(speed)
        mediaId = null
    }
}
