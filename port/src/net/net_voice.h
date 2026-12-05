#ifndef GEVR_NET_VOICE_H
#define GEVR_NET_VOICE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void netVoicePermissionResult(int granted);
int netVoiceHasPermission(void);
int netVoiceCaptureReady(void);
int netVoiceCaptureFailed(void);
int netVoiceIsMuted(void);
int netVoiceSlotSpeaking(uint8_t slot);
void netVoiceSetMuted(int muted);
void netVoiceToggleMuted(void);
int netVoiceMuteOthers(void);              /* Mute everyone (GE32's): the other players' voices silent here */
void netVoiceSetMuteOthers(int muted);
void netVoiceSetTalk(int held);   /* the Talk binding held this frame (input.c) */
int netVoiceTalking(void);        /* Push to talk / Toggle is sending: the HUD's indicator */
int netVoiceTalkWanted(void);     /* a mode that needs the binding, in a voice session, with a mic */
void netVoicePause(void);
void netVoiceResume(void);
void netVoiceReset(void);
void netVoiceForgetSlot(uint8_t slot);
void netVoiceTick(void);
void netVoicePlayersTick(void);
int netPlayersWereTicked(void);
int netStagePlayersTicked(void);   /* the players have run since the stage loaded: its events may go out */
void netPlayersTickedReset(void);
void netVoiceReceive(uint8_t slot, uint32_t sequence, const uint8_t *packet, uint16_t size);
void netVoiceMix(int16_t *stereo, size_t frames);

#ifdef __cplusplus
}
#endif
#endif
