#include <reg51.h>
#include <intrins.h>
#define uint unsigned int
#define uchar unsigned char
#define LCD1602_DB  P0      //LCD数据总线
#define LCD_DataPort P0

sbit Trig = P2^0; 
sbit Echo = P2^1; 
sbit KeyAddLower = P3^3; //增加下限报警值的按键
sbit KeySubLower = P3^2; //减小下限报警值的按键
sbit KeyAddUpper = P3^1; //增加上限报警值的按键
sbit KeySubUpper = P3^0; //减小上限报警值的按键 
sbit Buzzer=P2^5;
sbit LCD_RS=P2^6;
sbit LCD_RW=P2^5;
sbit LCD_EN=P2^7;

// 电机PWM
sbit MotorPWM = P1^0;   // PWM输出 → ULN2003的IN1（对应OUT1）
uchar pwm_duty = 50;    // PWM占空比 0~100 越大电机越快
uchar pwm_cnt = 0;      // PWM计数器

uint lower_Alarm = 10; 
uint upper_Alarm = 450; 
uint t;

void LCD_Delay()
{
	unsigned char i, j;
	i = 2;
	j = 239;
	do
	{
		while (--j);
	} while (--i);
}

void LCD_WriteCommand(unsigned char Command)
{
	LCD_RS=0;//写指令模式
	LCD_RW=0;
	LCD_DataPort=Command;
	LCD_EN=1;
	LCD_Delay();
	LCD_EN=0;
	LCD_Delay();
}

void LCD_WriteData(unsigned char Data)
{
	LCD_RS=1;//写数据模式
	LCD_RW=0;
	LCD_DataPort=Data;
	LCD_EN=1;
	LCD_Delay();
	LCD_EN=0;
	LCD_Delay();
}

void LCD_SetCursor(unsigned char Line,unsigned char Column)
{
	if(Line==1)
	{
		LCD_WriteCommand(0x80|(Column-1));
	}
	else if(Line==2)
	{
		LCD_WriteCommand(0x80|(Column-1+0x40));
	}
}

void LCD_Init()
{
	LCD_WriteCommand(0x38);//设置数据接口，两行显示，5*7点阵
	LCD_WriteCommand(0x0c);//显示开，关光标，不闪烁
	LCD_WriteCommand(0x06);//读写数据后地址自动加一，光标移动
	LCD_WriteCommand(0x01);//清屏光标归位
}

void LCD_ShowString(unsigned char Line,unsigned char Column,char *String)
{
	unsigned char i;
	LCD_SetCursor(Line,Column);
	for(i=0;String[i]!='\0';i++)
	{
		LCD_WriteData(String[i]);
	}
}

int LCD_Pow(int X,int Y)
{
	unsigned char i;
	int Result=1;
	for(i=0;i<Y;i++)
	{
		Result*=X;
	}
	return Result;
}

void LCD_ShowNum(unsigned char Line,unsigned char Column,unsigned int Number,unsigned char Length)
{
	unsigned char i;
	LCD_SetCursor(Line,Column);
	for(i=Length;i>0;i--)
	{
		LCD_WriteData(Number/LCD_Pow(10,i-1)%10+'0');
	}
}

void Delay(unsigned int xms)
{
	unsigned char i, j;
	while(xms--)
	{
		i = 2;
		j = 239;
		do
		{
			while (--j);
		} while (--i);
	}
}

void Buzzer_Delay500us()		
{
	unsigned char i;
	_nop_();
	i = 247;
	while (--i);
}//1KHz蜂鸣

void Buzzer_Time(unsigned int ms)
{
	unsigned int i;
	for(i=0;i<ms*2;i++)
	{
		Buzzer=!Buzzer;
		Buzzer_Delay500us();
	}
}

void start() 
{
     Trig = 1; 
     Delay(1); 
     Trig = 0; 
}

void measure_distance() 
{
     while(!Echo); 
     TR0 = 1; 
     while(Echo); 
     TR0 = 0; 
     t = TH0*256+TL0; 
     t = t*1.7/100; 
	   TH0 = 0;
	   TL0 = 0;
}

//定时器1初始化 - 用于产生PWM
void Timer1_Init()
{
    TMOD |= 0x10;   // 定时器1，模式1（16位定时）
    TH1 = 0xFF;     // 约100us中断一次（11.0592MHz）
    TL1 = 0xA4;
    ET1 = 1;        // 开定时器1中断
    EA  = 1;        // 开总中断
    TR1 = 1;        // 启动定时器1
}

// 定时器1中断服务函数
void Timer1_ISR() interrupt 3
{
    TH1 = 0xFF;     // 重装初值
    TL1 = 0xA4;
    
    pwm_cnt++;
    if(pwm_cnt >= 100)   // 100个中断 = 一个PWM周期 ≈ 10ms
    {
        pwm_cnt = 0;
    }
    
    if(pwm_cnt < pwm_duty)
    {
        MotorPWM = 1;    // 高电平时ULN2003导通，电机转
    }
    else
    {
        MotorPWM = 0;    // 低电平时ULN2003截止，电机停
    }
}

// 距离近 → 转速慢；距离远 → 转速快
void Distance_to_MotorSpeed()
{
    // 设定调速范围：10cm ~ 200cm
    // <10cm  → 占空比 20%（最慢，保证电机不停止）
    // >200cm → 占空比 90%（最快）
    // 中间线性映射
    
    if(t < 10)
    {
        pwm_duty = 20;
    }
    else if(t > 200)
    {
        pwm_duty = 90;
    }
    else
    {
        pwm_duty = (uchar)(t * 0.39 + 16);
    }
}

void main()
{
     TMOD = 0x01; 
     TH0 = 0; 
     TL0 = 0; 
     LCD_Init(); 
     
     //初始化电机PWM
     Timer1_Init();
     
     while(1)
     {
        start(); 
        measure_distance();
        
        //根据距离调节电机转速
        Distance_to_MotorSpeed();
        
		LCD_ShowString(1,1,"Distance:");
        LCD_ShowString(1,10,' ');
        LCD_ShowString(1,14,"cm");
        LCD_ShowNum(1,11,t,3);   
        Delay(10);
        
        if(t < lower_Alarm || t > upper_Alarm) //距离小于10或大于450报警
        {
            Buzzer_Time(100);
        }
        
        if (!KeyAddLower) //增加下限报警值的按键按下
        {    Delay(100); 
            if (!KeyAddLower) //再次判断
            {
				LCD_ShowString(2,1,"UP:");
				LCD_ShowString(2,9,"LOW:");
				LCD_ShowNum(2,4,upper_Alarm,3);	//显示上限值
				LCD_ShowNum(2,13,lower_Alarm,3);
                lower_Alarm++; //按下报警限度增加
            }
            while (!KeyAddUpper); //等待按键释放
        }
		
        if (!KeySubLower) //减小下限报警值的按键按下
        {
			Delay(100); 
            if (!KeySubLower) //再次判断
            {
				LCD_ShowString(2,1,"UP:");
				LCD_ShowString(2,9,"LOW:");
				LCD_ShowNum(2,4,upper_Alarm,3);	//显示上限值
				LCD_ShowNum(2,13,lower_Alarm,3);
                lower_Alarm--; //按下报警限度减小
            }
            while (!KeySubLower); //等待按键释放
        }
		
        if (!KeyAddUpper) //增加上限报警值的按键按下
        {
            Delay(100); 
            if (!KeyAddUpper) //再次判断
            {
				LCD_ShowString(2,1,"UP:");
				LCD_ShowString(2,9,"LOW:");
				LCD_ShowNum(2,4,upper_Alarm,3);	//显示上限值
				LCD_ShowNum(2,13,lower_Alarm,3);
                upper_Alarm++; //按下报警限度减小
            }
            while (!KeyAddUpper); //等待按键释放
        }
		
        if (!KeySubUpper) //减小上限报警值的按键按下
        {
            Delay(100); 
            if (!KeySubUpper) //再次判断
            {
				LCD_ShowString(2,1,"UP:");
				LCD_ShowString(2,9,"LOW:");
				LCD_ShowNum(2,4,upper_Alarm,3);	//显示上限值
				LCD_ShowNum(2,13,lower_Alarm,3);
                if (upper_Alarm > lower_Alarm) //按下报警限度要大于下限报警限度
                {
                    upper_Alarm--; //按下报警限度减小
                }
            }
            while (!KeySubUpper); //等待按键释放
    }
  }
}