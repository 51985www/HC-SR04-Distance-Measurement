#include <reg51.h>
#include <intrins.h>
#define uchar unsigned char	
#define uint  unsigned int	

sfr ISP_DATA  = 0xe2;		// 数据寄存器
sfr ISP_ADDRH = 0xe3;		// 地址寄存器高八位
sfr ISP_ADDRL = 0xe4;		// 地址寄存器低八位
sfr ISP_CMD   = 0xe5;		// 命令寄存器
sfr ISP_TRIG  = 0xe6;		// 命令触发寄存器
sfr ISP_CONTR = 0xe7;		// 命令寄存器

sbit LcdRs_P   = P1^1;		// LCD1602的RS管脚
sbit LcdRw_P   = P1^2;		// LCD1602的RW管脚
sbit LcdEn_P   = P1^3;		// LCD1602的EN管脚

sbit Trig2_P   = P3^5;		// 超声波模块2的Trig管脚
sbit Echo2_P   = P3^6;		// 超声波模块2的Echo管脚

sbit KeySet_P  = P2^2;		// 设置按键的管脚
sbit KeyDown_P = P2^1;		// 减按键的管脚
sbit KeyUp_P   = P2^0;		// 加按键的管脚
sbit Buzzer_P  = P2^3;		// 蜂鸣器的管脚
sbit Led2_P    = P3^4;		// 传感器2报警灯

//步进电机引脚定义
sbit STEP_A = P2^4;         // ULN2003 1B输入 → 电机A相
sbit STEP_B = P2^5;         // ULN2003 2B输入 → 电机B相
sbit STEP_C = P2^6;         // ULN2003 3B输入 → 电机C相
sbit STEP_D = P2^7;         // ULN2003 4B输入 → 电机D相

uint gAlarm;				// 报警距离变量

//==========【新增：步进电机相关全局变量】==========
uchar code step_tab[4] = {0x01,0x02,0x04,0x08}; // 四相四拍时序
uchar step_index = 0;       // 当前拍序
uint  step_cnt = 0;         // 累计步数（用于计算转速）
uint  speed_rpm = 0;        // 转速 r/min
uint  step_delay = 20;      // 步进间隔延时(ms)，越小转速越快
uint  speed_timer = 0;      // 转速计算计时(ms)

/* 单片机内部EEPROM不使能*/
void ISP_Disable()
{
	ISP_CONTR = 0;
	ISP_ADDRH = 0;
	ISP_ADDRL = 0;
}

unsigned char EEPROM_Read(unsigned int add)
{
	ISP_DATA  = 0x00;
	ISP_CONTR = 0x83;
	ISP_CMD   = 0x01;
	ISP_ADDRH = (unsigned char)(add>>8);
	ISP_ADDRL = (unsigned char)(add&0xff);
	ISP_TRIG  = 0x46;
	ISP_TRIG  = 0xB9;
	_nop_();
	ISP_Disable();
	return (ISP_DATA);
}

void EEPROM_Write(unsigned int add,unsigned char ch)
{
	ISP_CONTR = 0x83;
	ISP_CMD   = 0x02;
	ISP_ADDRH = (unsigned char)(add>>8);
	ISP_ADDRL = (unsigned char)(add&0xff);
	ISP_DATA  = ch;
	ISP_TRIG  = 0x46;
	ISP_TRIG  = 0xB9;
	_nop_();
	ISP_Disable();
}

void Sector_Erase(unsigned int add)	  
{
	ISP_CONTR = 0x83;
	ISP_CMD   = 0x03;
	ISP_ADDRH = (unsigned char)(add>>8);
	ISP_ADDRL = (unsigned char)(add&0xff);
	ISP_TRIG  = 0x46;
	ISP_TRIG  = 0xB9;
	_nop_();
	ISP_Disable();
}

void DelayMs(uint time)
{
	uint i,j;
	for(i=0;i<time;i++)
		for(j=0;j<112;j++);
}

/*1602液晶写命令函数*/
void LcdWriteCmd(uchar cmd)
{ 
	LcdRs_P = 0;
	LcdRw_P = 0;
	LcdEn_P = 0;
	P0=cmd;
	DelayMs(2);
	LcdEn_P = 1;
	DelayMs(2);
	LcdEn_P = 0;
}

/*1602液晶写数据函数*/
void LcdWriteData(uchar dat)
{
	LcdRs_P = 1;
	LcdRw_P = 0;
	LcdEn_P = 0;
	P0=dat;
	DelayMs(2);
	LcdEn_P = 1;
	DelayMs(2);
	LcdEn_P = 0;
}

/*液晶光标定位函数*/
void LcdGotoXY(uchar line,uchar column)
{
	if(line==0)        
		LcdWriteCmd(0x80+column);
	if(line==1)        
		LcdWriteCmd(0x80+0x40+column);
}

/*液晶输出字符串函数*/
void LcdPrintStr(uchar *str)
{
	while(*str!='\0')
	LcdWriteData(*str++);
}

/*液晶输出数字（3位）*/
void LcdPrintNum(uint num)
{
	LcdWriteData(num/100+0x30);
	LcdWriteData(num%100/10+0x30);
	LcdWriteData(num%10+0x30);
}

/*1602液晶功能初始化*/
void LcdInit()
{
	LcdWriteCmd(0x38);
	LcdWriteCmd(0x0C);
	LcdWriteCmd(0x06);
	LcdWriteCmd(0x01);
}

/*1602液晶显示内容初始化【修改：增加转速显示行】*/
void LcdShowInit()
{	
	LcdGotoXY(0,0);
	LcdPrintStr("Dist:    cm     ");  // 第0行：距离
	LcdGotoXY(1,0);
	LcdPrintStr("Speed:   rpm    ");  // 第1行：转速
}

/*计算传感器2测量到的距离*/
uint GetDistance2(void)
{
	uint ss;
	TH0=0;
	TL0=0;
	Trig2_P=1;
	DelayMs(1);
	Trig2_P=0;
	while(!Echo2_P);
	TR0=1;
	while(Echo2_P);
	TR0=0;
	ss=((TH0*256+TL0)*0.034)/2;
	return ss;
}

/*按键扫描*/
void KeyScanf()
{
	if(KeySet_P==0)
	{
		LcdGotoXY(0,0);
		LcdPrintStr("   Alarm Set    ");
		LcdGotoXY(1,0);
		LcdPrintStr("  alarm=   cm   ");
		LcdGotoXY(1,8);
		LcdPrintNum(gAlarm);
		DelayMs(10);
		while(!KeySet_P);
		DelayMs(10);

		while(1)
		{		
			if(KeyDown_P==0)
			{
				if(gAlarm>2)
					gAlarm--;
				LcdGotoXY(1,8);
				LcdPrintNum(gAlarm);
				DelayMs(300);
			}
			if(KeyUp_P==0)
			{
				if(gAlarm<400)
					gAlarm++;
				LcdGotoXY(1,8);
				LcdPrintNum(gAlarm);
				DelayMs(300);
			}		
			if(KeySet_P==0)
			{
				break;
			}	
		}
		LcdShowInit();
		DelayMs(10);
		while(!KeySet_P);
		DelayMs(10);
		Sector_Erase(0x2000);
		EEPROM_Write(0x2000,gAlarm/100);
		EEPROM_Write(0x2001,gAlarm%100);
	}	
}

/*传感器2报警判断*/
void AlarmJudge2(uint ss)
{
	if(ss<gAlarm)
	{
		Led2_P=0;
	}
	else
	{
		Led2_P=1;
	}
	
	if(Led2_P==0)
	{
		Buzzer_P=0;
	}
	else
	{
		Buzzer_P=1;
	}
}

/* 报警值初始化*/
void AlarmInit()
{
	gAlarm=EEPROM_Read(0x2000)*100+EEPROM_Read(0x2001);

	if((gAlarm==0)||(gAlarm>400))
	{
		gAlarm=25;
	}
}

//==========【新增：步进电机走一拍】==========
void Step_Single(void)
{
	STEP_A = step_tab[step_index] & 0x01;
	STEP_B = (step_tab[step_index] >> 1) & 0x01;
	STEP_C = (step_tab[step_index] >> 2) & 0x01;
	STEP_D = (step_tab[step_index] >> 3) & 0x01;
	step_index++;
	if(step_index >= 4)
		step_index = 0;
	step_cnt++;         // 累计步数
}

//==========【新增：根据距离计算步进延时】==========
// 距离越大 → step_delay越小 → 转速越快
void Step_SpeedCtrl(uint dist)
{
	if(dist < 5)
		step_delay = 50;    // 极近，最慢
	else if(dist < 15)
		step_delay = 35;    // 近，低速
	else if(dist < 30)
		step_delay = 20;    // 中距，中速
	else if(dist < 60)
		step_delay = 10;    // 远，高速
	else
		step_delay = 5;     // 极远，最快
}

//==========【新增：计算转速(rpm)】==========
// 28BYJ-48减速步进：4096步/圈
// 转速 = 步数 × 60 / (4096 × 秒数)
void Calc_Speed(void)
{
	speed_rpm = (step_cnt * 60) / 4096;
	step_cnt = 0;   // 清零重新统计
}

/*主函数【修改：增加步进电机控制与转速显示】*/
void main()
{
	uchar i;
	uint dist;
	LcdInit();
	LcdShowInit();
	AlarmInit();
	TMOD = 0x01;
	Trig2_P=0;
	
	STEP_A = 0;     // 步进电机初始停止
	STEP_B = 0;
	STEP_C = 0;
	STEP_D = 0;

	while(1)
	{
		/* 读取距离 */
		dist=GetDistance2();
		
		/* 根据距离调整步进电机转速 */
		Step_SpeedCtrl(dist);
		
		/* 显示距离 */
		LcdGotoXY(0,5);
		LcdPrintNum(dist);
		
		/* 显示转速 */
		LcdGotoXY(1,6);
		LcdPrintNum(speed_rpm);
		
		/* 报警判断 */
		AlarmJudge2(dist);
		
		/* 步进电机走步 + 按键扫描 + 转速计时 */
		for(i=0;i<15;i++)
		{
			Step_Single();              // 走一步
			DelayMs(step_delay);        // 步进间隔（决定转速）
			speed_timer += step_delay;
			
			// 每1秒计算一次转速
			if(speed_timer >= 1000)
			{
				Calc_Speed();
				speed_timer = 0;
			}
			
			KeyScanf();                 // 扫描按键
		}
	}
}