# (1) Menus: Cubase takes the keyboard focus back right after a click into a plug-in. JUCE then closes a
#     choice box again at once (it opens on mouse-down, while the focus is still there). The menu now stays
#     until the person chooses, clicks elsewhere or changes to another program.
# (2) JUCE does not hand on two things that Spatzelino needs from the VST3 host:
#  - the full channel information (unique channel id, position before/after the fader ...)
#  - the raw process data (chord field, chord and scale events, offline / prefetch mode)
# This script adds two small hooks. It stops the build if JUCE changes and a place is not found.
# Run: cmake -DJUCE_DIR=<dir> -P PatchJuce.cmake   (safe to run twice)
set(H "${JUCE_DIR}/modules/juce_audio_processors_headless/utilities/juce_VST3ClientExtensions.h")
set(W "${JUCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")

function(insert_after file anchor text)
    file(READ "${file}" c)
    string(FIND "${c}" "SPATZELINO:${ARGV3}" done)
    if (NOT done EQUAL -1)
        return()
    endif()
    string(FIND "${c}" "${anchor}" p)
    if (p EQUAL -1)
        message(FATAL_ERROR "PatchJuce: place not found in ${file}: ${anchor}")
    endif()
    string(FIND "${c}" "${anchor}" last REVERSE)
    if (NOT p EQUAL last)
        message(FATAL_ERROR "PatchJuce: place is not unique in ${file}: ${anchor}")
    endif()
    string(LENGTH "${anchor}" n)
    math(EXPR e "${p} + ${n}")
    string(SUBSTRING "${c}" 0 ${e} a)
    string(SUBSTRING "${c}" ${e} -1 b)
    file(WRITE "${file}" "${a}${text}${b}")
endfunction()

insert_after("${H}" "virtual bool getPluginHasMainInput() const  { return true; }"
"

    // SPATZELINO:hooks (added by cmake/PatchJuce.cmake)
    /** Raw Steinberg::Vst::IAttributeList of the channel. Called on the host's thread. */
    virtual void spatzelinoChannelContext (void* /*attributeList*/) {}
    /** Raw Steinberg::Vst::ProcessData, before JUCE processes it. Called on the audio thread. */
    virtual void spatzelinoProcessData (void* /*processData*/, int /*processMode*/) {}
" "hooks")

insert_after("${W}" "tresult PLUGIN_API setChannelContextInfos (Vst::IAttributeList* list) override
    {"
"
        // SPATZELINO:channel
        if (auto* spatzelinoInstance = getPluginInstance())
            if (auto* ext = spatzelinoInstance->getVST3ClientExtensions(); ext != nullptr && list != nullptr)
                ext->spatzelinoChannelContext (list);
" "channel")

insert_after("${W}" "if ((processSetup.symbolicSampleSize == Vst::kSample64) != pluginInstance->isUsingDoublePrecision())
            return kResultFalse;"
"

        // SPATZELINO:process
        if (auto* ext = pluginInstance->getVST3ClientExtensions())
            ext->spatzelinoProcessData (&data, (int) data.processMode);
" "process")
set(M "${JUCE_DIR}/modules/juce_gui_basics/menus/juce_PopupMenu.cpp")
insert_after("${M}" "hasAnyJuceCompHadFocus = false, keyboardHasEntered = false;"
"
    bool spatzelinoReleased = false;   // SPATZELINO:menumember" "menumember")
insert_after("${M}" "bool doesAnyJuceCompHaveFocus()
    {
        if (! detail::WindowingHelpers::isForegroundOrEmbeddedProcess (componentAttachedTo))
            return false;"
"

        // SPATZELINO:menufocus
        const bool spatzelinoDown = ComponentPeer::getCurrentModifiersRealtime().isAnyMouseButtonDown();
        if (! spatzelinoDown)
            spatzelinoReleased = true;
        if (windowCreationTime != 0)
            return ! (spatzelinoDown && spatzelinoReleased && ! isOverAnyMenu()
                      && ! (componentAttachedTo != nullptr && componentAttachedTo->reallyContains (componentAttachedTo->getMouseXYRelative(), true)));
" "menufocus")
set(N "${JUCE_DIR}/modules/juce_gui_basics/native/juce_Windowing_windows.cpp")
insert_after("${N}" "if ((peer->getStyleFlags() & windowIsTemporary) != 0)"
"
                            // SPATZELINO:killfocus - the host took the focus back: keep the menu (the menu itself watches for a change of program)
                            if (DWORD spatzelinoPid = 0; wParam != 0 && (GetWindowThreadProcessId ((HWND) wParam, &spatzelinoPid), spatzelinoPid != GetCurrentProcessId()))" "killfocus")
message(STATUS "PatchJuce: hooks present")
