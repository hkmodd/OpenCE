/* A sound queued from a byte into its samples (sound_dsound_xbox.c's
dsound_port_queue_sound_from, for coop_sound_sync.c): an idle channel starts
there, at its block's start; a channel that plays already queues it as it
always has; and the byte is that one call's, never the next sound's. Given an
end too (vr_reload_sound.c) the channel's packets stop there. */
#include "harness.h"
#include "types.inc"

static struct dsound_globals dsound_globals;
static struct sound_permutation sounds[2];
static long filled_from[8];
static int fills,mapped;
#define channel_get(i) (&dsound_globals.channels[i])
#define IDirectSound_CommitDeferredSettings(...) 0
#define dsound_error(...) CHECK(FALSE,"DirectSound error")
#define match_vassert(...) ((void)0)
/* (a virtual channel maps to the actual channel of its number, or to none) */
static short dsound_virtual_touch(short virtual_channel_index){return mapped?virtual_channel_index:NONE;}
/* the first packet is queued from where the channel starts */
static void dsound_channel_fill(short index)
{
 CHECK(fills<8,"filled too often");
 filled_from[fills++]=dsound_globals.channels[index].sample_offset;
}
/* the packets a channel sends */
#define cache_base_address unknown1
#define SOUND_CACHE_SIZE 0x400000
#define interrupt_time_error(result,text) CHECK(FALSE,"%s",text)
#define IDirectSoundStream_Process(stream,packet,none) sent_packet(packet)
#define sound_cache_sound_hardware_lock(sound) ((void)0)
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif
static unsigned char cache[36*2000];
static long sent_first,sent_last;
static char temporary[256];
static void *physical_memory_get_sound_cache_base_address(void){return cache;}
static long sent_packet(XMEDIAPACKET const *packet)
{
 long at=(long)((unsigned char *)packet->pvBuffer-cache);
 if(sent_first<0)sent_first=at;
 else CHECK(at==sent_last,"a packet from %ld after one to %ld",at,sent_last);
 sent_last=at+(long)packet->dwMaxSize;
 return 0;
}
#include "under_test.inc"
/* all that the channel plays of its sound, from its first byte to its last */
static void played(short channel)
{
 sent_first=sent_last=-1;
 while(dsound_globals.channels[channel].playing_permutation&&!dsound_globals.channels[channel].queued_permutation)
  /* (a block alone is sent whole, and then nothing) */
  CHECK(dsound_channel_queue_packet(channel)||!dsound_globals.channels[channel].playing_permutation,"no packet");
}

static void setup(void)
{
 memset(&dsound_globals,0,sizeof(dsound_globals));memset(sounds,0,sizeof(sounds));
 dsound_globals.actual_channel_count=2;
 sounds[0].samples.size=36*1000;sounds[1].samples.size=36*1000;
 /* channel 0 Xbox ADPCM stereo, channel 1 uncompressed */
 dsound_globals.channels[0].type_flags=(short)(FLAG(_sound_channel_compressed_bit)|FLAG(_sound_channel_stereo_bit));
 dsound_globals.channels[1].type_flags=0;
 fills=0;mapped=TRUE;
}

int main(int argc,char **argv)
{
 char const *name=argc>1?argv[1]:"";
 setup();
 if(!strcmp(name,"from"))
 {
  /* a stereo ADPCM block is 72 bytes: byte 7310 is in the one from 7272 (a mono one's from 7308) */
  dsound_port_queue_sound_from(0,&sounds[0],7310,0);
  CHECK(fills==1&&filled_from[0]==7272,"an idle channel started from byte %ld",filled_from[0]);
  CHECK(dsound_globals.channels[0].state==_sound_channel_playing,"the channel is not playing");
 }
 else if(!strcmp(name,"uncompressed"))
 {
  /* an uncompressed channel's sample is 4 bytes */
  dsound_port_queue_sound_from(1,&sounds[1],4002,0);
  CHECK(fills==1&&filled_from[0]==4000,"an uncompressed channel started from byte %ld",filled_from[0]);
 }
 else if(!strcmp(name,"next-sound"))
 {
  /* the next sound, queued as sounds are, starts at its beginning */
  dsound_port_queue_sound_from(0,&sounds[0],7300,0);
  dsound_globals.channels[1].state=_sound_channel_idle;
  dsound_virtual_queue_sound(1,&sounds[1]);
  CHECK(fills==2&&filled_from[1]==0,"the next sound started from byte %ld",filled_from[1]);
 }
 else if(!strcmp(name,"no-channel"))
 {
  /* a virtual channel with no actual one queues nothing, and the byte is not kept for the next */
  mapped=FALSE;
  dsound_port_queue_sound_from(0,&sounds[0],7300,0);
  CHECK(fills==0,"a virtual channel with no channel played");
  mapped=TRUE;
  dsound_virtual_queue_sound(0,&sounds[0]);
  CHECK(fills==1&&filled_from[0]==0,"the byte was kept for the next sound: from %ld",filled_from[0]);
 }
 else if(!strcmp(name,"playing"))
 {
  /* a channel that plays queues the sound to follow, from its beginning as always */
  dsound_globals.channels[0].state=_sound_channel_playing;
  dsound_port_queue_sound_from(0,&sounds[1],7300,0);
  CHECK(fills==0&&dsound_globals.channels[0].queued_permutation==&sounds[1]&&
   dsound_globals.channels[0].state==_sound_channel_queued,"a playing channel did not queue it");
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_virtual_queue_sound(0,&sounds[0]);
  CHECK(fills==1&&filled_from[0]==0,"the byte was kept for the next sound: from %ld",filled_from[0]);
 }
 else if(!strcmp(name,"outside"))
 {
  /* a byte outside the sound starts it at its beginning */
  dsound_port_queue_sound_from(0,&sounds[0],36*1000,0);
  CHECK(fills==1&&filled_from[0]==0,"a byte past the sound started from %ld",filled_from[0]);
  dsound_globals.channels[1].state=_sound_channel_idle;
  dsound_port_queue_sound_from(1,&sounds[1],-8,0);
  CHECK(fills==2&&filled_from[1]==0,"a byte before the sound started from %ld",filled_from[1]);
 }
 else if(!strcmp(name,"piece"))
 {
  sounds[0].unknown1=sounds[1].unknown1=(unsigned long)(size_t)cache;
  /* from a block to a block, in the middle of the sound */
  dsound_port_queue_sound_from(0,&sounds[0],7310,14500);
  played(0);
  CHECK(sent_first==7272&&sent_last==14472,"it played %ld to %ld",sent_first,sent_last);
  /* the next sound whole, a piece before it stopped on the way too */
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_port_queue_sound_from(0,&sounds[0],7272,14472);
  dsound_globals.channels[0].playing_permutation=NULL;
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_virtual_queue_sound(0,&sounds[1]);
  played(0);
  CHECK(sent_first==0&&sent_last==36*1000,"the next one played %ld to %ld",sent_first,sent_last);
  /* nothing of it: a block; an end past the sound: its end */
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_port_queue_sound_from(0,&sounds[0],0,1);
  played(0);
  CHECK(sent_first==0&&sent_last==72,"nothing played %ld to %ld",sent_first,sent_last);
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_port_queue_sound_from(0,&sounds[0],7272,36*5000);
  played(0);
  CHECK(sent_first==7272&&sent_last==36*1000,"past its end it played %ld to %ld",sent_first,sent_last);
  /* one queued behind a piece is whole */
  dsound_globals.channels[0].state=_sound_channel_idle;
  dsound_port_queue_sound_from(0,&sounds[0],7272,14472);
  dsound_virtual_queue_sound(0,&sounds[1]);
  sent_first=sent_last=-1;
  while(dsound_globals.channels[0].queued_permutation)
   CHECK(dsound_channel_queue_packet(0),"no packet");
  CHECK(sent_last==14472,"the piece played to %ld",sent_last);
  played(0);
  CHECK(sent_first==0&&sent_last==36*1000,"the one behind played %ld to %ld",sent_first,sent_last);
 }
 else
 {
  fprintf(stderr,"unknown case %s\n",name);
  return 2;
 }
 return 0;
}
