/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */


/*
 * ON-BOARD LED: PA5
 * USER BUTTON: PC13
 */

#include "main.h"

#define RCC_BASE 0x40023800
#define EXTI_BASE 0x40013C00
#define SYSCFG_BASE 0x40013800
#define GPIOA_BASE 0x40020000
#define GPIOC_BASE 0x40020800
#define TIM2_BASE 0x40000000

#define RCC_AHB1ENR (*(volatile uint32_t *) (RCC_BASE + 0x30))
#define RCC_APB1ENR (*(volatile uint32_t *) (RCC_BASE + 0x40))
#define RCC_APB2ENR (*(volatile uint32_t *) (RCC_BASE + 0x44))

#define EXTI_IMR (*(volatile uint32_t *) (EXTI_BASE + 0x00)) // interrupt mask register
#define EXTI_FTSR (*(volatile uint32_t *) (EXTI_BASE + 0x0C)) // falling trigger selection register
#define EXTI_PR (*(volatile uint32_t *) (EXTI_BASE + 0x14)) // pending register

#define SYSCFG_EXTICR4 (*(volatile uint32_t *) (SYSCFG_BASE + 0x14)) // EXTIx mapping for pins 12-15

#define TIM2_CR1 (*(volatile uint32_t *) (TIM2_BASE + 0x00)) // control register
#define TIM2_PSC (*(volatile uint32_t *) (TIM2_BASE + 0x28)) // prescaler register
#define TIM2_ARR (*(volatile uint32_t *) (TIM2_BASE + 0x2C)) // auto-reload register

#define TIM2_CCMR1 (*(volatile uint32_t *) (TIM2_BASE + 0x18)) // capture/compare mode register 1
#define TIM2_CCER (*(volatile uint32_t *) (TIM2_BASE + 0x20)) // capture/compare enable register
#define TIM2_CCR1 (*(volatile uint32_t *) (TIM2_BASE + 0x34)) // capture/compare register 1

#define TIM2_DIER (*(volatile uint32_t *) (TIM2_BASE + 0x0C)) // DMA/interrupt enable register
#define TIM2_SR (*(volatile uint32_t *) (TIM2_BASE + 0x10)) // status register (bit 0 = Update Interrupt Flag)


// ON-BOARD LED (PA5)
#define GPIOA_MODER (*(volatile uint32_t *) (GPIOA_BASE + 0x00)) // want alternate function mode
#define GPIOA_AFRL (*(volatile uint32_t *) (GPIOA_BASE + 0x20)) // using PA5 -> ARFL
#define GPIOA_ODR (*(volatile uint32_t *) (GPIOA_BASE + 0x14)) // for toggling LED state

// USER BUTTON (PC13)
#define GPIOC_MODER (*(volatile uint32_t *) (GPIOC_BASE + 0x00)) // want input mode


volatile uint8_t button_pressed = 0;
volatile uint8_t toggle = 0;
volatile uint8_t led_on = 0;

// FSM for the LED modes
typedef enum {
	OFF,
	SOLID,
	BLINK,
	NUM_STATES
} State;

State state = OFF;

State next_state(State current) {
	return (current + 1) % NUM_STATES;
}


void LED_INIT(void) {
	RCC_AHB1ENR |= (1U << 0); // enable GPIOA clock

	// Set PA5 to output mode (5*2 = pin 5, 2 bits per pin)
	GPIOA_MODER &= ~(0x3U << (5 * 2)); // write 00 (clear)
	GPIOA_MODER |= (0x1U << (5 * 2)); // write 01 (output)
}

void BUTTON_INIT(void) {
	RCC_AHB1ENR |= (1U << 2); // enable GPIOC clock
	RCC_APB2ENR |= (1U << 14); // enable SYSCFG clock (for EXTI)

	// Set PC13 to input mode (13*2 = pin 13, 2 bits per pin)
	GPIOC_MODER &= ~(0x3U << (13 * 2)); // write 00 (input)

	// Enable EXTI on PC13
	SYSCFG_EXTICR4 &= ~(0xFU << 4); // write 0000 to EXTI13 (clear)
	SYSCFG_EXTICR4 |= (0x2U << 4); // write 0010 to EXTI13 (PCx port)

	// Set PC13 to falling edge trigger enabled
	EXTI_FTSR |= (1U << 13); // bit[13] = 1 (enable)

	// Set PC13 interrupt request to unmasked
	EXTI_IMR |= (1U << 13); // bit[13] = 1 (enable)

	NVIC_SetPriority(EXTI15_10_IRQn, 0);
	NVIC_EnableIRQ(EXTI15_10_IRQn);
}

void TIMER_INIT(void) {
	RCC_APB1ENR |= (1U << 0); // enable TIM2 clock

	TIM2_PSC = 16000 - 1; // prescale to 1 kHz
	TIM2_ARR = 250 - 1; // target frequency = 4 Hz

	TIM2_DIER |= (1U << 0); // bit[0] = 1 (update interrupt enable)

	TIM2_CR1 |= (1U << 0); // bit[0] = 1 (counter enable)

	NVIC_SetPriority(TIM2_IRQn, 0);
	NVIC_EnableIRQ(TIM2_IRQn);
}

void LED_RESET(void) {
	GPIOA->BSRR = (1U << (5+16)); // atomic reset
	led_on = 0;
}

void LED_SET(void) {
	GPIOA->BSRR = (1U << 5); // atomic set
	led_on = 1;
}

void LED_BLINK(void) {
	if (toggle) {
		toggle = 0; // clear toggle flag

		if (led_on) {
			LED_RESET();
		}
		else {
			LED_SET();
		}
	}
}

void BUTTON_DETECT(void) {
	if (button_pressed == 1) {
		button_pressed = 0; // clear pressed flag

		state = next_state(state);
	}
}

int main(void) {
	LED_INIT();
	BUTTON_INIT();
	TIMER_INIT();

	while (1) {
		BUTTON_DETECT();

		switch (state) {
			case OFF:
				LED_RESET();
				break;
			case SOLID:
				LED_SET();
				break;
			case BLINK:
				LED_BLINK();
				break;
		}
	}
}

void EXTI15_10_IRQHandler(void) {

	// EXTI_PR is a W1C (write-1-to-clear) register - use direct assignment instead of
	// read-modify-write, otherwise you are unintentionally clearing other bits

	if (EXTI_PR & (1U << 13)) {
		EXTI_PR = (1U << 13); // clear pending flag using direct assignment

		button_pressed = 1; // set pressed flag
	}
}

void TIM2_IRQHandler(void) {
	if (TIM2_SR & (1U << 0)) {
		TIM2_SR &= ~(1U << 0); // clear Update Interrupt Flag

		if (state == BLINK) {
			toggle = 1; // set toggle flag
		}
	}
}



