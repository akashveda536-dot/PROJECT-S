#include <stdint.h>

// 1. REGISTER ADDRESSES

#define RCC_AHB1ENR   (*(volatile uint32_t*)0x40023830)
#define RCC_APB1ENR   (*(volatile uint32_t*)0x40023840)

#define GPIOA_MODER   (*(volatile uint32_t*)0x40020000)
#define GPIOA_ODR     (*(volatile uint32_t*)0x40020014)

#define GPIOB_MODER   (*(volatile uint32_t*)0x40020400)
#define GPIOB_OSPEEDR (*(volatile uint32_t*)0x40020408)
#define GPIOB_AFRH    (*(volatile uint32_t*)0x40020424)

#define GPIOC_MODER   (*(volatile uint32_t*)0x40020800)
#define GPIOC_ODR     (*(volatile uint32_t*)0x40020814)

#define SPI2_CR1      (*(volatile uint32_t*)0x40003800)
#define SPI2_SR       (*(volatile uint32_t*)0x40003808)
#define SPI2_DR       (*(volatile uint8_t *)0x4000380C)

// 2. TFT PIN CONTROL

#define CS_LOW()    (GPIOA_ODR &= ~(1U<<0))
#define CS_HIGH()   (GPIOA_ODR |=  (1U<<0))

#define DC_LOW()    (GPIOA_ODR &= ~(1U<<1))
#define DC_HIGH()   (GPIOA_ODR |=  (1U<<1))

#define RST_LOW()   (GPIOC_ODR &= ~(1U<<2))
#define RST_HIGH()  (GPIOC_ODR |=  (1U<<2))

// 3. COLOUR

#define GREEN  0x07E0

// 4. DELAY

void delay_ms(uint32_t ms)
{
    while(ms--)
    {
        for(volatile uint32_t i=0; i<16000; i++);
    }
}

// 5. GPIO INITIALIZATION

void GPIO_INIT(void)
{
    RCC_AHB1ENR |= (1U<<0) | (1U<<1) | (1U<<2);

    // PA0 and PA1 OUTPUT
    GPIOA_MODER &= ~((3U<<0) | (3U<<2));
    GPIOA_MODER |=  ((1U<<0) | (1U<<2));

    // PC2 OUTPUT
    GPIOC_MODER &= ~(3U<<4);
    GPIOC_MODER |=  (1U<<4);

    // PB13 and PB15 SPI ALTERNATE FUNCTION
    GPIOB_MODER &= ~((3U<<26) | (3U<<30));
    GPIOB_MODER |=  ((2U<<26) | (2U<<30));

    GPIOB_AFRH &= ~((15U<<20) | (15U<<28));
    GPIOB_AFRH |=  ((5U<<20) | (5U<<28));

    GPIOB_OSPEEDR |= (3U<<26) | (3U<<30);

    CS_HIGH();
    DC_HIGH();
    RST_HIGH();
}

// 6. SPI INITIALIZATION

void SPI2_INIT(void)
{
    RCC_APB1ENR |= (1U<<14);

    SPI2_CR1 = 0;

    SPI2_CR1 |= (1U<<2);  // MASTER
    SPI2_CR1 |= (1U<<9);  // SSM
    SPI2_CR1 |= (1U<<8);  // SSI
    SPI2_CR1 |= (1U<<3);  // CLOCK DIVISION

    SPI2_CR1 |= (1U<<6);  // SPI ENABLE
}

// 7. SEND ONE BYTE

void SPI_SEND(uint8_t data)
{
    while(!(SPI2_SR & (1U<<1)));

    SPI2_DR = data;

    while(!(SPI2_SR & (1U<<0)));

    volatile uint8_t dummy = SPI2_DR;
    (void)dummy;

    while(SPI2_SR & (1U<<7));
}

// 8. SEND COMMAND

void LCD_CMD(uint8_t cmd)
{
    DC_LOW();
    CS_LOW();

    SPI_SEND(cmd);

    CS_HIGH();
}

// 9. SEND DATA

void LCD_DATA(uint8_t data)
{
    DC_HIGH();
    CS_LOW();

    SPI_SEND(data);

    CS_HIGH();
}

// 10. DISPLAY INITIALIZATION

void LCD_INIT(void)
{
    // 1. Hardware Reset
    RST_LOW();
    delay_ms(20);

    RST_HIGH();
    delay_ms(150);

    // 2. Software Reset
    LCD_CMD(0x01);
    delay_ms(150);

    // 3. Sleep Out
    LCD_CMD(0x11);
    delay_ms(120);

    // 4.(Set orientation and BGR color order)
    LCD_CMD(0x36);
    LCD_DATA(0x08);

    // 5.Pixel Format (Set 16-bit RGB565 color)
    LCD_CMD(0x3A);
    LCD_DATA(0x05);

    // 6. Display Inversion OFF
    LCD_CMD(0x20);

    // 7. Display ON
    LCD_CMD(0x29);
    delay_ms(50);
}

// 11. SET FULL DISPLAY WINDOW

void LCD_WINDOW(void)
{
    LCD_CMD(0x2A);

    LCD_DATA(0x00);
    LCD_DATA(0x00);
    LCD_DATA(0x00);
    LCD_DATA(0xEF);

    LCD_CMD(0x2B);

    LCD_DATA(0x00);
    LCD_DATA(0x00);
    LCD_DATA(0x01);
    LCD_DATA(0x3F);

    LCD_CMD(0x2C);
}

// 12. DISPLAY GREEN COLOUR

void LCD_GREEN(void)
{
    LCD_WINDOW();

    DC_HIGH();
    CS_LOW();

    for(uint32_t i=0; i<76800; i++)
    {
    	 SPI_SEND(GREEN >> 8);
    	 SPI_SEND(GREEN & 0xFF);
    }

    CS_HIGH();
}

// 13. MAIN

int main(void)
{
    GPIO_INIT();

    SPI2_INIT();

    LCD_INIT();

    LCD_GREEN();

    while(1)
    {
    }
}
