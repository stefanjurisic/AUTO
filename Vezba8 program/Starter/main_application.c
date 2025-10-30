// STANDARD INCLUDES
#include <stdio.h>l.g 
#include <conio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// KERNEL INCLUDES
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "timers.h"
#include "extint.h"

// HARDWARE SIMULATOR UTILITY FUNCTIONS  
#include "HW_access.h"


// SERIAL SIMULATOR CHANNEL TO USE 
#define COM_CH_0 (0)
#define COM_CH_1 (1)


// TASK PRIORITIES 
#define	TASK_SERIAL_SEND_PRI		( tskIDLE_PRIORITY + 2 )
#define TASK_SERIAl_REC_PRI			( tskIDLE_PRIORITY + 3 )
#define	SERVICE_TASK_PRI			( tskIDLE_PRIORITY + 1 )

#define PUNA_BATERIJA 80

// TASKS: FORWARD DECLARATIONS 
void SerialSend_Task(void* pvParameters);
void SerialReceive_Task(void* pvParameters);
void SerialSend1_Task(void* pvParameters);
void SerialReceive1_Task(void* pvParameters);
void Proracun_Task(void* pvParameters);
void LEDBar_Task(void* pvParameters);

// TRASNMISSION DATA - CONSTANT IN THIS APPLICATION 
static const char trigger[] = "XYZ";
static int16_t t_point, t_point1;


// RECEPTION DATA BUFFER - COM 0
#define R_BUF_SIZE (32)
static uint8_t r_buffer[R_BUF_SIZE] ;
static uint8_t r_buffer1[R_BUF_SIZE];
static int16_t r_point, r_point1;

static double_t MINBAT, MAXBAT, PP;
static uint16_t BAT_PROC, KM;
static uint16_t BAT_START, BAT_STOP;



// 7-SEG NUMBER DATABASE - ALL HEX DIGITS [ 0 1 2 3 4 5 6 7 8 9 A B C D E F ]
static const char hexnum[] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71 };


// GLOBAL OS-HANDLES 
static SemaphoreHandle_t LED_INT_BinarySemaphore;
static SemaphoreHandle_t TBE_BinarySemaphore;
static SemaphoreHandle_t RXC_BinarySemaphore;
static SemaphoreHandle_t PCRXC_BinarySemaphore;
static SemaphoreHandle_t s1;

static QueueHandle_t NaponBaterije_Queue;

// STRUCTURES


// INTERRUPTS //
static uint32_t OnLED_ChangeInterrupt(void) {	// OPC - ON INPUT CHANGE - INTERRUPT HANDLER 
	BaseType_t xHigherPTW = pdFALSE;
	xSemaphoreGiveFromISR(LED_INT_BinarySemaphore, &xHigherPTW);
	portYIELD_FROM_ISR(xHigherPTW);
}

static uint32_t prvProcessTBEInterrupt(void) {	// TBE - TRANSMISSION BUFFER EMPTY - INTERRUPT HANDLER 
	BaseType_t xHigherPTW = pdFALSE;

	xSemaphoreGiveFromISR(TBE_BinarySemaphore, &xHigherPTW);
	portYIELD_FROM_ISR(xHigherPTW);
}

static uint32_t prvProcessRXCInterrupt(void) {	// RXC - RECEPTION COMPLETE - INTERRUPT HANDLER 
	BaseType_t xHigherPTW = pdFALSE;

	if (get_RXC_status(0) != 0)
		xSemaphoreGiveFromISR(RXC_BinarySemaphore, &xHigherPTW);
	if (get_RXC_status(1) != 0)
		xSemaphoreGiveFromISR(PCRXC_BinarySemaphore, &xHigherPTW);

	portYIELD_FROM_ISR(xHigherPTW);
}


// MAIN - SYSTEM STARTUP POINT 
void main_demo(void) {
	// INITIALIZATION OF THE PERIPHERALS
	init_7seg_comm();
	init_LED_comm();
	init_serial_uplink(COM_CH_0);		// inicijalizacija serijske TX na kanalu 0
	init_serial_downlink(COM_CH_0);	// inicijalizacija serijske RX na kanalu 0
	init_serial_uplink(COM_CH_1);		// inicijalizacija serijske TX na kanalu 1
	init_serial_downlink(COM_CH_1);	// inicijalizacija serijske RX na kanalu 1
	set_LED_BAR(0, 0x00);
	set_LED_BAR(1, 0x00);
	// INTERRUPT HANDLERS
	vPortSetInterruptHandler(portINTERRUPT_SRL_OIC, OnLED_ChangeInterrupt);		// ON INPUT CHANGE INTERRUPT HANDLER 
	vPortSetInterruptHandler(portINTERRUPT_SRL_TBE, prvProcessTBEInterrupt);	// SERIAL TRANSMITT INTERRUPT HANDLER 
	vPortSetInterruptHandler(portINTERRUPT_SRL_RXC, prvProcessRXCInterrupt);	// SERIAL RECEPTION INTERRUPT HANDLER 

	// BINARY SEMAPHORES
	LED_INT_BinarySemaphore = xSemaphoreCreateBinary();	// CREATE LED INTERRUPT SEMAPHORE 
	TBE_BinarySemaphore = xSemaphoreCreateBinary();		// CREATE TBE SEMAPHORE - SERIAL TRANSMIT COMM 
	RXC_BinarySemaphore = xSemaphoreCreateBinary();		// CREATE RXC SEMAPHORE - SERIAL RECEIVE COMM
	PCRXC_BinarySemaphore = xSemaphoreCreateBinary();
	s1 = xSemaphoreCreateBinary();
	// QUEUES
	
	NaponBaterije_Queue = xQueueCreate(2, sizeof(double_t));

	// TASKS 
	xTaskCreate(SerialSend_Task, "STx", configMINIMAL_STACK_SIZE, NULL, TASK_SERIAL_SEND_PRI, NULL);	// SERIAL TRANSMITTER TASK 
	xTaskCreate(SerialReceive_Task, "SRx", configMINIMAL_STACK_SIZE, NULL, TASK_SERIAl_REC_PRI, NULL);	// SERIAL RECEIVER TASK 
	r_point = 0;
	xTaskCreate(SerialSend1_Task, "STx1", configMINIMAL_STACK_SIZE, NULL, TASK_SERIAL_SEND_PRI, NULL);	// SERIAL TRANSMITTER TASK 
	xTaskCreate(SerialReceive1_Task, "SRx1", configMINIMAL_STACK_SIZE, NULL, TASK_SERIAl_REC_PRI, NULL);	// SERIAL RECEIVER TASK 
	r_point1 = 0;
	xTaskCreate(Proracun_Task, "P", configMINIMAL_STACK_SIZE, NULL, SERVICE_TASK_PRI, NULL);
	xTaskCreate(LEDBar_Task, "ST", configMINIMAL_STACK_SIZE, NULL, SERVICE_TASK_PRI, NULL);

	
	// START SCHEDULER
	vTaskStartScheduler();
	while (1);
}








// TASKS: IMPLEMENTATIONS
void SerialSend_Task(void* pvParameters) {
		
	t_point = 0;
		
		while (1) {
			
			if (t_point > (sizeof(trigger) - 1))
			{
				t_point = 0;
				vTaskDelay(pdMS_TO_TICKS(1000));
			}
			send_serial_character(COM_CH_0, trigger[t_point++]);
			xSemaphoreTake(TBE_BinarySemaphore, portMAX_DELAY);// kada se koristi predajni interapt
			
			xSemaphoreGive(s1);
		}
}

void SerialSend1_Task(void* pvParameters) {

	t_point1 = 0;
	uint8_t slanje_pc[6];
	uint16_t jedinice = 0, desetice = 0, stotine = 0;

	while (1) {


		xSemaphoreTake(s1, portMAX_DELAY);

		jedinice = BAT_PROC % 10;
		desetice = (BAT_PROC / 10) % 10;
		stotine = BAT_PROC / 100;

		slanje_pc[2] = jedinice + 48;
		slanje_pc[1] = desetice + 48;
		slanje_pc[0] = stotine + 48;
		slanje_pc[3] = '%';
		slanje_pc[4] = '_';
		slanje_pc[5] = '_';


		if (t_point1 > (sizeof(slanje_pc) - 1))
		{
			t_point1 = 0;
			vTaskDelay(pdMS_TO_TICKS(1000));
		}

		send_serial_character(COM_CH_1, slanje_pc[t_point1++]);
		
	}
}


void SerialReceive_Task(void* pvParameters) {
	
	uint8_t cc = 0, bat = 0;
	double_t broj1 = 0, broj2 = 0, sum = 0;

	while (1)
	{
		xSemaphoreTake(RXC_BinarySemaphore, portMAX_DELAY);// ceka na serijski prijemni interapt
		get_serial_character(COM_CH_0, &cc);//ucitava primljeni karakter u promenjivu cc
		//printf("KANAL 0: primio karakter: %u\n", (unsigned)cc);// prikazuje primljeni karakter u cmd prompt

		r_buffer[r_point++] = cc;
		broj1 = r_buffer[0] - 48;
		broj2 = r_buffer[2] - 48;
		
		if (r_point > 2)
		{	
			
			sum = ((broj1 * 10) + broj2) / 10;

			xQueueSend(NaponBaterije_Queue, &sum, portMAX_DELAY);
					
			sum = 0;
			
			r_buffer[0] = 0;
			r_buffer[2] = 0;

			r_point = 0;
		}
	}
}

void SerialReceive1_Task(void* pvParameters) {
	
	uint8_t cc;
	double_t broj1 = 0, broj2 = 0, broj3 = 0, sum = 0, sum1 = 0;

	while (1) 
	{
		xSemaphoreTake(PCRXC_BinarySemaphore, portMAX_DELAY);// ceka na serijski prijemni interapt
		get_serial_character(COM_CH_1, &cc);//ucitava primljeni karakter u promenjivu cc
		
		
		r_buffer1[r_point1++] = cc;
		

		if (r_point1 == 6)
		{
							
			broj1 = r_buffer1[3] - 48;				
			broj2 = r_buffer1[5] - 48;
			broj3 = r_buffer1[2] - 48;

			sum = ((broj1 * 10) + broj2) / 10;
			sum1 = broj3 * 10 + broj1;

			if ((char)r_buffer1[0] == 'M' && (char)r_buffer1[1] == 'I' && (char)r_buffer1[2] == 'N')
			{
				MINBAT = sum;
	
				r_point1 = 0;
				
			}

			else if ((char)r_buffer1[0] == 'M' && (char)r_buffer1[1] == 'A' && (char)r_buffer1[2] == 'X')
			{
				MAXBAT = sum;
				
				r_point1 = 0;
			}

			else if ((char)r_buffer1[0] == 'P' && (char)r_buffer1[1] == 'P')
			{
				PP = sum1;
				
				r_point1 = 0;
			}

			else if ((char)r_buffer1[0] == 'S' && (char)r_buffer1[1] == 'T' && (char)r_buffer1[2] == 'A' )
			{
				
				
				
				BAT_START = BAT_PROC;
				printf("START !!!!!!!\n");
				set_LED_BAR(1, 0x02);

				r_point1 = 0;
			}

			else if ((char)r_buffer1[0] == 'S' && (char)r_buffer1[1] == 'T' && (char)r_buffer1[2] == 'O' )
			{
				
				
				
				BAT_STOP = BAT_PROC;
				printf("STOP !!!!!!!\n");
				set_LED_BAR(1, 0x00);

				r_point1 = 0;
			}

			r_buffer1[0] = 0;
			r_buffer1[1] = 0;
			r_buffer1[2] = 0;
			r_buffer1[3] = 0;
			r_buffer1[4] = 0;
			r_buffer1[5] = 0;
			sum = 0;
			sum1 = 0;
		}
	}

}






void Proracun_Task(void* pvParameters) {

	double_t naponb, bat_proc, km;
	
	while (1)
	{
		xQueueReceive(NaponBaterije_Queue, &naponb, portMAX_DELAY);
		printf("stigao : %f\n", naponb);
		printf("MIN: %f\n", MINBAT);
		printf("MAX : %f\n", MAXBAT);
		printf("PP : %f\n", PP);

		bat_proc = 100*(naponb - MINBAT) / (MAXBAT - MINBAT);
		BAT_PROC = (uint16_t)bat_proc;

		printf("BATERIJA U PROCENTIMA %u\n", BAT_PROC);
		
		km = bat_proc * PUNA_BATERIJA / PP ; // npr. ((100kwh * 0.5) / 10 kwh [na 100km]) * 100km 
		KM = (uint16_t)km;
		printf("OSTALO JOS %u KM\n", KM);
		
		if (BAT_PROC < 10)
		{
			printf("UPOZORENJE !!!!!!!\n");
			set_LED_BAR(0, 0x02);
		}
		else 
		{
			set_LED_BAR(0, 0x00);
		}
		
	}


}

void LEDBar_Task (void* pvParameters)
{
	
	uint16_t i;
	uint8_t d;
	uint8_t podaci[6];
	uint16_t BAT_RAZ = 0;


	while (1)
	{
		xSemaphoreTake(LED_INT_BinarySemaphore, portMAX_DELAY);
		get_LED_BAR(2, &d);
		
		printf("TASTER %u KM\n",d);
		if (d == 1)
		{

			i = 3;
			do
			{
				i--;
				select_7seg_digit(i);
				set_7seg_digit(hexnum[BAT_PROC % 10]);
				BAT_PROC /= 10;
			} while (i > 0);

		}
		
		else if (d == 2)
		{

			i = 4;
			do
			{
				i--;
				select_7seg_digit(i);
				set_7seg_digit(hexnum[KM % 10]);
				KM /= 10;
			} while (i > 0);

		}

		else if (d == 4)
		{
			BAT_RAZ = BAT_START - BAT_STOP;

			i = 3;
			do
			{
				i--;
				select_7seg_digit(i);
				set_7seg_digit(hexnum[BAT_RAZ % 10]);
				BAT_RAZ /= 10;
			} while (i > 0);

		}
		
		
	}

}






// namestiti proveru ako je ista vrednost baterija ne slati ponovo