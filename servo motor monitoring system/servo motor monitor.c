
#include <stdint.h>

/* =========================================================
   STM32F411RET6 - SERVO POSITION CONTROL & MONITORING
   Bare-metal register programming

   POT       : PA0
   SERVO     : PA6 / TIM3_CH1
   BUTTON    : PA8 (active LOW)
   RGB       : PB0, PB1, PB2
   OLED SCL  : PB8
   OLED SDA  : PB9

   Clock assumed: 16 MHz HSI
   OLED: SSD1306 128x64, address 0x3C
   ========================================================= */

/* RCC */
#define RCC_AHB1ENR  (*(volatile uint32_t*)0x40023830)
#define RCC_APB1ENR  (*(volatile uint32_t*)0x40023840)
#define RCC_APB2ENR  (*(volatile uint32_t*)0x40023844)

/* GPIOA */
#define GPIOA_MODER  (*(volatile uint32_t*)0x40020000)
#define GPIOA_OTYPER (*(volatile uint32_t*)0x40020004)
#define GPIOA_OSPEEDR (*(volatile uint32_t*)0x40020008)
#define GPIOA_PUPDR  (*(volatile uint32_t*)0x4002000C)
#define GPIOA_IDR    (*(volatile uint32_t*)0x40020010)
#define GPIOA_ODR    (*(volatile uint32_t*)0x40020014)
#define GPIOA_AFRL   (*(volatile uint32_t*)0x40020020)

/* GPIOB */
#define GPIOB_MODER  (*(volatile uint32_t*)0x40020400)
#define GPIOB_OTYPER (*(volatile uint32_t*)0x40020404)
#define GPIOB_PUPDR  (*(volatile uint32_t*)0x4002040C)
#define GPIOB_IDR    (*(volatile uint32_t*)0x40020410)
#define GPIOB_ODR    (*(volatile uint32_t*)0x40020414)

/* ADC */
#define ADC1_SR      (*(volatile uint32_t*)0x40012000)
#define ADC1_CR1     (*(volatile uint32_t*)0x40012004)
#define ADC1_CR2     (*(volatile uint32_t*)0x40012008)
#define ADC1_SMPR2   (*(volatile uint32_t*)0x40012010)
#define ADC1_SQR1    (*(volatile uint32_t*)0x4001202C)
#define ADC1_SQR3    (*(volatile uint32_t*)0x40012034)
#define ADC1_DR      (*(volatile uint32_t*)0x4001204C)
#define ADC_CCR      (*(volatile uint32_t*)0x40012304)

/* TIM3 */
#define TIM3_CR1     (*(volatile uint32_t*)0x40000400)
#define TIM3_EGR     (*(volatile uint32_t*)0x40000414)
#define TIM3_CCMR1   (*(volatile uint32_t*)0x40000418)
#define TIM3_CCER    (*(volatile uint32_t*)0x40000420)
#define TIM3_PSC     (*(volatile uint32_t*)0x40000428)
#define TIM3_ARR     (*(volatile uint32_t*)0x4000042C)
#define TIM3_CCR1    (*(volatile uint32_t*)0x40000434)

/* OLED */
#define SCL (1U << 8)       /* PB8 */
#define SDA (1U << 9)       /* PB9 */
#define OLED_ADDR 0x3C

/* Variables */
volatile uint32_t adc_value = 0;
volatile uint32_t angle = 90;
volatile uint32_t pulse = 1500;
volatile uint32_t button = 0;

/* =========================================================
   DELAY
   ========================================================= */

void DelayMs(uint32_t ms)
{
    volatile uint32_t i;

    while(ms--)
    {
        for(i = 0; i < 4000; i++);
    }
}

void I2C_Delay(void)
{
    volatile uint32_t i;

    for(i = 0; i < 40; i++);
}

/* =========================================================
   GPIO INITIALIZATION
   ========================================================= */

void GPIO_Init(void)
{
    RCC_AHB1ENR |= (1U << 0) | (1U << 1);

    /* PA0 Analog input */
    GPIOA_MODER &= ~(3U << 0);
    GPIOA_MODER |=  (3U << 0);

    /* PA6 TIM3_CH1 AF2 */
    GPIOA_MODER &= ~(3U << 12);
    GPIOA_MODER |=  (2U << 12);

    GPIOA_AFRL &= ~(0xFU << 24);
    GPIOA_AFRL |=  (2U << 24);

    /* PA8 button input with pull-up */
    GPIOA_MODER &= ~(3U << 16);
    GPIOA_PUPDR &= ~(3U << 16);
    GPIOA_PUPDR |=  (1U << 16);

    /* PB0, PB1, PB2 RGB outputs */
    GPIOB_MODER &= ~((3U << 0) | (3U << 2) | (3U << 4));
    GPIOB_MODER |=  ((1U << 0) | (1U << 2) | (1U << 4));

    /* PB8, PB9 OLED outputs */
    GPIOB_MODER &= ~((3U << 16) | (3U << 18));
    GPIOB_MODER |=  ((1U << 16) | (1U << 18));

    /* Open drain for I2C */
    GPIOB_OTYPER |= SCL | SDA;

    /* Release I2C lines */
    GPIOB_ODR |= SCL | SDA;
}

/* =========================================================
   ADC
   ========================================================= */

void ADC_Init(void)
{
    RCC_APB2ENR |= (1U << 8);

    /* ADC clock divided by 4 */
    ADC_CCR &= ~(3U << 16);
    ADC_CCR |=  (1U << 16);

    ADC1_CR1 = 0;

    /* Long sampling time */
    ADC1_SMPR2 &= ~(7U << 0);
    ADC1_SMPR2 |=  (7U << 0);

    /* Channel 0 */
    ADC1_SQR1 = 0;
    ADC1_SQR3 = 0;

    /* Enable ADC */
    ADC1_CR2 |= (1U << 0);
}

uint32_t ADC_Read(void)
{
    ADC1_CR2 |= (1U << 30);

    while(!(ADC1_SR & (1U << 1)));

    return ADC1_DR & 0xFFFU;
}

/* =========================================================
   SERVO PWM
   ========================================================= */

void Servo_Init(void)
{
    RCC_APB1ENR |= (1U << 1);

    /* 16 MHz / 16 = 1 MHz timer counter */
    TIM3_PSC = 15;

    /* 20 ms period = 50 Hz */
    TIM3_ARR = 19999;

    /* Initial position 90 degrees */
    TIM3_CCR1 = 1500;

    /* PWM mode 1 */
    TIM3_CCMR1 &= ~(7U << 4);
    TIM3_CCMR1 |=  (6U << 4);
    TIM3_CCMR1 |=  (1U << 3);

    /* Enable channel */
    TIM3_CCER |= (1U << 0);

    /* Enable timer */
    TIM3_CR1 |= (1U << 0);

    TIM3_EGR |= (1U << 0);
}

/* =========================================================
   RGB LED
   Assumes common-cathode RGB LED
   ========================================================= */

void RGB_Set(uint8_t r, uint8_t g, uint8_t b)
{
    GPIOB_ODR &= ~((1U << 0) | (1U << 1) | (1U << 2));

    if(r) GPIOB_ODR |= (1U << 0);
    if(g) GPIOB_ODR |= (1U << 1);
    if(b) GPIOB_ODR |= (1U << 2);
}

/* =========================================================
   BUTTON
   PA8 active LOW
   ========================================================= */

void Button_Init(void)
{
    GPIOA_MODER &= ~(3U << 16);

    GPIOA_PUPDR &= ~(3U << 16);
    GPIOA_PUPDR |=  (1U << 16);
}

uint32_t Button_Read(void)
{
    return !(GPIOA_IDR & (1U << 8));
}

/* =========================================================
   SOFTWARE I2C FOR OLED
   ========================================================= */

void SCL_High(void) { GPIOB_ODR |= SCL; }
void SCL_Low(void)  { GPIOB_ODR &= ~SCL; }

void SDA_High(void) { GPIOB_ODR |= SDA; }
void SDA_Low(void)  { GPIOB_ODR &= ~SDA; }

void I2C_Start(void)
{
    SDA_High();
    SCL_High();
    I2C_Delay();

    SDA_Low();
    I2C_Delay();

    SCL_Low();
}

void I2C_Stop(void)
{
    SDA_Low();
    SCL_High();
    I2C_Delay();

    SDA_High();
    I2C_Delay();
}

void I2C_WriteByte(uint8_t data)
{
    uint8_t i;

    for(i = 0; i < 8; i++)
    {
        SCL_Low();

        if(data & 0x80)
            SDA_High();
        else
            SDA_Low();

        I2C_Delay();

        SCL_High();
        I2C_Delay();

        data <<= 1;
    }

    SCL_Low();

    /* Release SDA during ACK */
    SDA_High();

    SCL_High();
    I2C_Delay();

    SCL_Low();
}

void OLED_Command(uint8_t cmd)
{
    I2C_Start();
    I2C_WriteByte(OLED_ADDR << 1);
    I2C_WriteByte(0x00);
    I2C_WriteByte(cmd);
    I2C_Stop();
}

void OLED_Data(uint8_t data)
{
    I2C_Start();
    I2C_WriteByte(OLED_ADDR << 1);
    I2C_WriteByte(0x40);
    I2C_WriteByte(data);
    I2C_Stop();
}

/* =========================================================
   OLED INITIALIZATION
   ========================================================= */

void OLED_Init(void)
{
    DelayMs(100);

    OLED_Command(0xAE);
    OLED_Command(0x20);
    OLED_Command(0x00);  /* Horizontal addressing */
    OLED_Command(0x40);
    OLED_Command(0xA1);
    OLED_Command(0xC8);
    OLED_Command(0xA6);
    OLED_Command(0xA8);
    OLED_Command(0x3F);
    OLED_Command(0xD3);
    OLED_Command(0x00);
    OLED_Command(0xD5);
    OLED_Command(0x80);
    OLED_Command(0xD9);
    OLED_Command(0xF1);
    OLED_Command(0xDA);
    OLED_Command(0x12);
    OLED_Command(0xDB);
    OLED_Command(0x40);
    OLED_Command(0x8D);
    OLED_Command(0x14);
    OLED_Command(0xAF);
}

/* =========================================================
   OLED FRAME BUFFER
   ========================================================= */

uint8_t OLED_Buffer[1024];

void OLED_ClearBuffer(void)
{
    uint32_t i;

    for(i = 0; i < 1024; i++)
        OLED_Buffer[i] = 0;
}

void OLED_Pixel(uint8_t x, uint8_t y)
{
    if(x >= 128 || y >= 64)
        return;

    OLED_Buffer[x + (y / 8) * 128] |= (1U << (y % 8));
}

/* =========================================================
   LARGE DIGIT FONT
   ========================================================= */

const uint8_t DigitFont[10][5] =
{
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */
    {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */
    {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
    {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */
    {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */
    {0x06,0x49,0x49,0x29,0x1E}  /* 9 */
};

/* Draw a digit enlarged */
void OLED_DrawDigit(uint8_t digit, uint8_t x, uint8_t y, uint8_t scale)
{
    uint8_t col, row, sx, sy;

    for(col = 0; col < 5; col++)
    {
        for(row = 0; row < 7; row++)
        {
            if(DigitFont[digit][col] & (1U << row))
            {
                for(sx = 0; sx < scale; sx++)
                {
                    for(sy = 0; sy < scale; sy++)
                    {
                        OLED_Pixel(x + col * scale + sx,
                                   y + row * scale + sy);
                    }
                }
            }
        }
    }
}

/* =========================================================
   OLED DISPLAY ANGLE ONLY
   ========================================================= */

void OLED_DisplayAngle(uint32_t angle)
{
    uint8_t hundreds, tens, ones;

    OLED_ClearBuffer();

    hundreds = angle / 100;
    tens    = (angle / 10) % 10;
    ones    = angle % 10;

    /* Center large digits */
    if(angle >= 100)
    {
        OLED_DrawDigit(hundreds, 25, 10, 6);
        OLED_DrawDigit(tens,     55, 10, 6);
        OLED_DrawDigit(ones,     85, 10, 6);
    }
    else if(angle >= 10)
    {
        OLED_DrawDigit(tens, 40, 10, 6);
        OLED_DrawDigit(ones, 70, 10, 6);
    }
    else
    {
        OLED_DrawDigit(ones, 55, 10, 6);
    }

    /* Transfer buffer to OLED */
    OLED_Command(0x21);
    OLED_Command(0);
    OLED_Command(127);

    OLED_Command(0x22);
    OLED_Command(0);
    OLED_Command(7);

    uint32_t i;

    I2C_Start();
    I2C_WriteByte(OLED_ADDR << 1);
    I2C_WriteByte(0x40);

    for(i = 0; i < 1024; i++)
        I2C_WriteByte(OLED_Buffer[i]);

    I2C_Stop();
}

/* =========================================================
   MAIN
   ========================================================= */

int main(void)
{
    uint32_t previous_angle = 90;
    uint32_t display_timer = 0;
    uint32_t moving_timer = 0;
    uint32_t is_moving = 0;

    GPIO_Init();
    ADC_Init();
    Servo_Init();
    Button_Init();
    OLED_Init();

    /* Start at center */
    angle = 90;
    pulse = 1500;
    TIM3_CCR1 = pulse;

    RGB_Set(0, 1, 0);
    OLED_DisplayAngle(angle);

    while(1)
    {
        button = Button_Read();

        /* BUTTON PRESSED */
        if(button)
        {
            angle = 90;
        }
        else
        {
            /* POTENTIOMETER CONTROL */
            adc_value = ADC_Read();

            angle = (adc_value * 180U) / 4095U;
        }

        /* Servo pulse mapping */
        pulse = 600U + ((angle * 1800U) / 180U);

        /* Update PWM */
        TIM3_CCR1 = pulse;

        /* Detect movement */
        if(angle != previous_angle)
        {
            is_moving = 1;
            moving_timer = 0;
            previous_angle = angle;
        }

        /* RGB status */
        if(button)
        {
            /* Yellow = button pressed */
            RGB_Set(1, 1, 0);
        }
        else if(is_moving)
        {
            /* Blue = changing angle */
            RGB_Set(0, 0, 1);
        }
        else
        {
            /* Green = potentiometer control */
            RGB_Set(0, 1, 0);
        }

        /* Display refresh */
        if(display_timer >= 150)
        {
            OLED_DisplayAngle(angle);
            display_timer = 0;
        }

        /* Movement indicator timeout */
        if(moving_timer >= 300)
        {
            is_moving = 0;
        }

        DelayMs(1);

        display_timer++;
        moving_timer++;
    }
}
