/*
 *  IRQH.C - IRQ Handler
 */

#include "common.h"
#include "../m68000/m68000.h"
#include "irqh.h"
#include "ioc.h"

#if defined (HAVE_CYCLONE)
extern struct Cyclone m68k;
typedef int32_t  FASTCALL C68K_INT_CALLBACK(int32_t level);
#elif defined (HAVE_MUSASHI)
typedef int32_t  FASTCALL C68K_INT_CALLBACK(int32_t level);
#endif /* HAVE_CYCLONE */ /* HAVE_MUSASHI */

static uint8_t	IRQH_IRQ[8];
static void	*IRQH_CallBack[8];

typedef uint32_t FASTCALL IRQH_HANDLER(uint8_t irq);

static IRQH_HANDLER IRQH_DefaultVector;
IRQH_HANDLER DMA_Int, SCC_Int, MFP_IntCallback, SASI_Int, Mcry_IntCB, MIDI_Int, FDC_Int, FDD_Int;

/* Every handler a device passes to IRQH_Int, at the number a state keeps for it.
 * A state holds a level's handler as this number, never as a pointer, so that a
 * state saved with an interrupt pending loads in a process that has not raised
 * one at that level yet (its IRQH_CallBack entry is still NULL there).
 * Append only: a number is a saved state's, and is never given another handler. */
static IRQH_HANDLER *const IRQH_Handlers[] =
{
	NULL,			/* 0: the level has never been raised */
	IRQH_DefaultVector,
	DMA_Int,
	SCC_Int,
	MFP_IntCallback,
	SASI_Int,
	Mcry_IntCB,
	MIDI_Int,
	FDC_Int,
	FDD_Int
};
#define IRQH_HANDLERS	(sizeof(IRQH_Handlers) / sizeof(IRQH_Handlers[0]))
/* What IRQH_HandlerID holds for a level after loading a state that has no numbers. */
#define IRQH_NO_ID	0xff

static uint8_t	IRQH_HandlerID[8];

int IRQH_StateAction(StateMem *sm, int load, int data_only)
{
	int i;
	SFORMAT StateRegs[] = 
	{
		SFARRAY(IRQH_IRQ, 8),
		SFARRAY(IRQH_HandlerID, 8),

		SFEND
	};

	if (load)
		memset(IRQH_HandlerID, IRQH_NO_ID, 8);
	else for (i=0; i<8; i++)
	{
		uint8_t id;
		for (id=IRQH_HANDLERS-1; id>0; id--)
			if ((void*)IRQH_Handlers[id]==IRQH_CallBack[i]) break;
		IRQH_HandlerID[i] = id;
	}

	return PX68KSS_StateAction(sm, load, data_only, StateRegs, "X68K_IRQH", false);
}

/* The handler of a pending level in a state saved before states held the
 * numbers: the device that raises that level. Level 1 has three (and level 4
 * two, of which a state holds only MIDI), and nothing in such a state says
 * which raised it: the I/O controller's request bits (0x80 the FDC's, 0x10
 * SASI's) are never cleared and the FDD has none. So level 1 is a guess, by
 * the enabled requests, the FDC's first as the commonest. */
static IRQH_HANDLER *IRQH_LegacyHandler(int level)
{
	switch (level)
	{
		case 1:
			if ((IOC_IntStat&0x84)==0x84) return FDC_Int;
			if ((IOC_IntStat&0x18)==0x18) return SASI_Int;
			if (IOC_IntStat&0x02) return FDD_Int;
			return FDC_Int;
		case 3: return DMA_Int;
		case 4: return MIDI_Int;	/* a state holds nothing of Mercury */
		case 5: return SCC_Int;
		case 6: return MFP_IntCallback;
	}
	return IRQH_DefaultVector;
}

/* After every section of a state has loaded (the level 1 rule reads IOC's). */
void IRQH_StateLoaded(void)
{
	int i;
	for (i=0; i<8; i++)
	{
		if (IRQH_HandlerID[i]<IRQH_HANDLERS)
			IRQH_CallBack[i] = (void*)IRQH_Handlers[IRQH_HandlerID[i]];
		else if (IRQH_IRQ[i])
			IRQH_CallBack[i] = (void*)IRQH_LegacyHandler(i);
	}
}

void IRQH_Init(void)
{
	memset(IRQH_IRQ, 0, 8);
}

static uint32_t FASTCALL IRQH_DefaultVector(uint8_t irq)
{
	IRQH_IRQCallBack(irq);
	return -1;
}


void IRQH_IRQCallBack(uint8_t irq)
{
	int i;
	IRQH_IRQ[irq&7] = 0;

#if defined (HAVE_CYCLONE)
	m68k.irq =0;
#elif defined (HAVE_C68K)
	C68k_Set_IRQ(&C68K, 0);
#elif defined (HAVE_MUSASHI)
	m68k_set_irq(0);
#endif /* HAVE_C68K */ /* HAVE_MUSASHI */

	for (i=7; i>0; i--)
	{
		if (IRQH_IRQ[i])
		{
#if defined (HAVE_CYCLONE)
			m68k.irq = i;
#elif defined (HAVE_C68K)
			C68k_Set_IRQ(&C68K, i);
#elif defined (HAVE_MUSASHI)
			m68k_set_irq(i);
#endif /* HAVE_C68K */ /* HAVE_MUSASHI */
			return;
		}
	}
}

void IRQH_Int(uint8_t irq, void* handler)
{
	int i;
	IRQH_IRQ[irq&7] = 1;
	if (handler==NULL)
		IRQH_CallBack[irq&7] = &IRQH_DefaultVector;
	else
		IRQH_CallBack[irq&7] = handler;
	for (i=7; i>0; i--)
	{
		if (IRQH_IRQ[i])
		{
#if defined (HAVE_CYCLONE)

			m68k.irq = i;
#elif defined (HAVE_C68K)
			C68k_Set_IRQ(&C68K, i);
#elif defined (HAVE_MUSASHI)
			m68k_set_irq(i);
#endif /* HAVE_C68K */ /* HAVE_MUSASHI */
			return;
		}
	}
}

int32_t my_irqh_callback(int32_t level)
{
   int i;
   C68K_INT_CALLBACK *func = IRQH_CallBack[level&7];
   int vect;

   /* A level acknowledged with no handler: the default one, not a call of NULL. */
   if (!func)
      func = (C68K_INT_CALLBACK*)&IRQH_DefaultVector;
   vect = (func)(level&7);

   for (i=7; i>0; i--)
   {
      if (IRQH_IRQ[i])
      {
#if defined (HAVE_CYCLONE)
         m68k.irq = i;
#elif defined (HAVE_C68K)
         C68k_Set_IRQ(&C68K, i);
#elif defined (HAVE_MUSASHI)
         m68k_set_irq(i);
#endif /* HAVE_C68K */ /* HAVE_MUSASHI */
         break;
      }
   }

   return (int32_t)vect;
}
