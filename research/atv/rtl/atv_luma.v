`include "ic705_params.vh"
module atv_luma(
 input wire yv,input wire [7:0] y,input wire snd, input wire [23:0] wa, input wire [7:0] wl8,
 input wire [1:0] color,input wire cs_v,input wire signed [19:0] cs_i,cs_q,
 input wire clk,rst,sv,ld,rs_v, input wire signed [23:0] rs_i,rs_q, input wire signed [17:0] si,sq, input wire [3:0] gain,
 output wire [31:0] al,ar,bl,br, output reg [15:0] slips
);
 wire rf_v;
 wire signed [23:0] rf_i,rf_q;
 fir_dec #(.NT(127),.D(16),.SH(16),.OW(24),.COEF_FILE("coef_atvrf.hex")) rf(
  .clk(clk),.rst(rst),.dv_in(rs_v),.i_in(rs_i>>>5),.q_in(rs_q>>>5),.dv_out(rf_v),.i_out(rf_i),.q_out(rf_q));
 function [7:0] rquant(input signed [23:0] v);
   reg signed [40:0] a;
   begin
    a=($signed({{17{v[23]}},v}) <<< gain)+41'sd512;
    a=a>>>10;
    rquant=a>127?8'h7f:a< -128?8'h80:a[7:0];
   end
 endfunction
 reg [15:0] rfword;
 always @(posedge clk) if(rst)rfword<=0;else if(rf_v)rfword<={rquant(rf_q),rquant(rf_i)};
 // Receive-only PAL. Preserve weak back-porch burst at the same Y gain.
 // One unit is 1/4 of the old chroma step. 0,1,2,3,5,8,13,21
 // use a signed 4-bit code with symmetric clipping and no DC bias.
 function [3:0] cquant(input signed [19:0] v);
  reg [19:0] mag;
  reg [34:0] q;
  reg [3:0] a;
  begin
   mag=v[19]? (~v + 20'd1) : v;
   q={15'b0,mag} << gain;
   a=q>=14333?7:q>=8853?6:q>=5480?5:q>=3373?4:q>=2108?3:q>=1265?2:q>=422?1:0;
   cquant=v[19]? (~a + 4'd1) : a;
  end
 endfunction
 reg [5:0] pre;
 wire mark=pre==32,valid=pre==33;
 // WFM /8 = 48 ksps. Full scale is +/-75 kHz deviation; clip on larger offsets.
 // One LSB per sample carries the MSB-first 0xAA55 + level byte every 24 frames.
 reg [4:0] bp;
 reg [22:0] bits;
 always @(posedge clk) begin
   if(rst || !valid || !snd) begin bp<=0; bits<=0; end
   else if(ld) begin
     bp<=bp==23 ? 0 : bp+1'b1;
     bits<=bp==0 ? {15'h2A55,wl8} : {bits[21:0],1'b0};
   end
 end
 wire [6:0] pcm = wa[23]==wa[22] ? wa[22:16] : {wa[23],{6{!wa[23]}}};
 wire [7:0] a8={pcm,(bp==0)||bits[22]};
 reg [7:0] pred,base;
 // Compare the strongest 125us plateaus in two independent windows.
 // In 48kHz slots one PAL field is 960. A 525 field is 800.8 (or 800);
 // 962 slots can contain two peaks, so also recognise twice that period.
 // Re-evaluate between every pair of records, including a live retune.
 reg [15:0] energy;
 reg [15:0] h1,h2,h3,h4,h5;
 reg [18:0] best;
 wire [18:0] strength={3'd0,energy}+h1+h2+h3+h4+h5;
 reg [12:0] age,goal;
 reg init;
 wire first=init?(age>=6 && age<968):(age>=470 && age<1430);
 wire second=init?(age>=978 && age<1940):(age>=1440 && age<2400);
 wire split=age==(init?13'd968:13'd1430);
 wire decide=age==(init?13'd1940:13'd2400);
 reg [12:0] peak1,peak2;
 wire [12:0] separation=peak2-peak1;
 reg fast;
 reg [12:0] est,next_start;
 wire [12:0] period=fast?13'd801:13'd960;
 wire [12:0] earliest=init?13'd1944:13'd2871;
 // Even a peak on the last window slot has 1344 clocks to settle.
 always @(posedge clk) begin
   fast<=(separation>=13'd784 && separation<=13'd818) ||
         (separation>=13'd1584 && separation<=13'd1620);
   est<=peak2+(fast?13'd795:13'd954);
   next_start<=est<earliest?est+period:est;
 end
 wire start=valid && ld && age==goal;
 always @(posedge clk) begin
   if(rst)begin pre<=0;energy<=0;h1<=0;h2<=0;h3<=0;h4<=0;h5<=0;
     age<=0;init<=1;goal<=2880;best<=0;peak1<=0;peak2<=0;
   end else begin
     if(yv)energy<=energy+y;
     if(ld) begin
       h1<=energy;h2<=h1;h3<=h2;h4<=h3;h5<=h4;energy<=yv?{8'd0,y}:0;
       if(!valid)pre<=pre+1'b1;
       if(valid)begin
         age<=age+1'b1;
         if(split)best<=0;
         if(first && strength>best)begin best<=strength;peak1<=age;end
         if(second && strength>best)begin best<=strength;peak2<=age;end
         // An empty window leaves the safe free-running goal in place.
         // With any input including noise and a format switch, never
         // overwrite the 2869-packet transmission in progress.
         if(decide && best!=0 && next_start>=earliest)goal<=next_start;
         if(start)begin age<=1;goal<=2880;best<=0;init<=0;end
       end
     end
   end
 end

 // Capture original groups 0..7 and 74..1273. The first 192
 // sync samples remain available. Each group has 112 Y and 6 IQ.
 reg [10:0] blocks,wp,rp;
 reg [6:0] ny;
 reg [4:0] wlane,lane;
 reg [5:0] packed_n;
 reg [11:0] outnum;
 reg [1:0] step;
 reg [95:0] sr,rd;
 reg [47:0] uv,uv_rd;
 reg [2:0] uvn,byte_idx;
 reg [9:0] cwptr,crptr;
 reg [3:0] read_phase;
 reg [23:0] iq;
 (* ramstyle = "M9K, no_rw_check" *) reg [95:0] fifo[0:2047];
 (* ramstyle = "M9K, no_rw_check" *) reg [47:0] cfifo[0:1023];
 wire recording=blocks<1274;
 wire keep=blocks<8 || blocks>=74;
 wire push=recording && keep && yv;
 wire seed_lane=wlane==0 || wlane==5 || wlane==10 || wlane==15;
 wire seed=seed_lane && packed_n==0;
 wire finish=push && packed_n==(seed_lane?6'd43:6'd47);
 wire group_done=recording && yv && ny==111;
 wire [1:0] code,next_step;
 wire [7:0] next_pred;
 fast_quant u_fast(.y(y),.pred(pred),.step(step),.code(code),.next_pred(next_pred),.next_step(next_step));
 wire [95:0] y_next={code,sr[95:2]};
 wire fresh_uv=cs_v && uvn<6;
 wire [47:0] uv_next=fresh_uv?{cquant(cs_q),cquant(cs_i),uv[47:8]}:uv;
 // Allow the first 8 groups to bridge the skipped part of vertical
 // blanking. The writer may start the next field while the reader
 // finishes the previous tail. Reset each pointer on its own event.
 wire launch=ld && valid && !init && age==48;
 wire active=outnum<2869;
 wire extra=lane[0] || lane==18;
 always @(posedge clk)begin
   if(finish) fifo[wp]<=y_next;
   if(group_done && keep) cfifo[cwptr]<=uv_next;
   rd<=fifo[rp];
   uv_rd<=cfifo[crptr];
 end
 always @(posedge clk)begin
   if(rst || start)begin
     blocks<=rst?11'd1274:11'd0; ny<=0; uvn<=0; uv<=0;
     wp<=0;cwptr<=0;wlane<=0;packed_n<=0;sr<=0;pred<=0;step<=1;
   end else if(recording)begin
     if(cs_v)begin uv<=uv_next;uvn<=uvn+1'b1;end
     if(yv)begin
       ny<=ny+1'b1;
       if(group_done)begin
         ny<=0;uvn<=0;blocks<=blocks+1'b1;
         if(keep)cwptr<=cwptr+1'b1;
       end
       if(keep)begin
         sr<=seed?{2'b0,y,86'd0}:y_next;
         pred<=seed?y:next_pred;step<=seed?2'd1:next_step;
         packed_n<=packed_n+1'b1;
         if(finish)begin
           wp<=wp+1'b1;packed_n<=0;
           wlane<=wlane==18?0:wlane+1'b1;
         end
       end
     end
   end
 end
 // 9 slots with two IQ bytes, 10 slots with three IQ bytes.
 // Allow two RAM clocks after crossing a six-byte group boundary.
 always @(posedge clk)begin
   if(rst)begin outnum<=2869;lane<=0;rp<=0;crptr<=0;byte_idx<=0;read_phase<=0;iq<=0;slips<=0;end
   else begin
     if((launch && outnum<2868) || (group_done && (uvn+cs_v)!=6 && blocks!=0))
       slips<=slips+1'b1;
     if(launch)begin
       outnum<=0;lane<=0;rp<=0;crptr<=0;byte_idx<=0;read_phase<=1;
     end else if(ld && active)begin
       outnum<=outnum+1'b1;rp<=rp+1'b1;
       lane<=lane==18?0:lane+1'b1;
       read_phase<=outnum==2868?0:1;
     end else if(read_phase!=0)begin
       read_phase<=read_phase+1'b1;
       if(read_phase==3 || read_phase==6 || read_phase==9)begin
         case(read_phase)
           3:iq[7:0]<=uv_rd[byte_idx*8+:8];
           6:iq[15:8]<=uv_rd[byte_idx*8+:8];
           default:iq[23:16]<=uv_rd[byte_idx*8+:8];
         endcase
         if(byte_idx==5)begin crptr<=crptr+1'b1;byte_idx<=0;end
         else byte_idx<=byte_idx+1'b1;
         if(read_phase==9 || (read_phase==6 && !extra))read_phase<=0;
       end
     end
   end
 end
 wire [7:0] tag=outnum==0?8'hfe:!active?8'hff:{1'b0,outnum[6:0]};
 wire [7:0] aud=snd?a8:8'd0;
 // cquant never emits a nibble of 8. Escaping only B12 preserves
 // unique FE start and FF idle in both monochrome and PAL colour.
 wire [7:0] esc=iq[7:0]==8'hfe ? 8'h88 : iq[7:0]==8'hff ? 8'h89 : iq[7:0];
 wire [23:0] chrom=active && extra?{iq[23:8],esc}:{iq[15:0],tag};
 wire [31:0] last=color?{aud,chrom}:{rfword,aud,tag};
 assign al=mark?(color?32'h705aa5d0:32'h705aa5e0):valid?rd[31:0]:0;
 assign ar=mark?~(color?32'h705aa5d0:32'h705aa5e0):valid?rd[63:32]:0;
 assign bl=mark?(color?32'h705aa5d1:32'h705aa5e1):valid?rd[95:64]:0;
 assign br=mark?~(color?32'h705aa5d1:32'h705aa5e1):valid?last:0;
endmodule

// SPDX-License-Identifier: GPL-3.0-or-later
// Each independent segment starts with a literal byte, step=1.
// Four memoryless error decisions, then a saturating step adjustment.
module fast_quant(
 input wire [7:0] y,pred,
 input wire [1:0] step,
 output wire [1:0] code,
 output wire [7:0] next_pred,
 output wire [1:0] next_step
);
 reg signed [8:0] threshold;
 reg [4:0] inner,outer;
 always @* begin
   case(step)
    0: begin inner=2; outer=8;  threshold=5;  end
    1: begin inner=3; outer=12; threshold=7;  end
    2: begin inner=5; outer=20; threshold=12; end
    default: begin inner=7; outer=28; threshold=17; end
   endcase
 end
 wire signed [8:0] err=$signed({1'b0,y})-$signed({1'b0,pred});
 wire big=(err>threshold)||(err< -threshold);
 assign code={~err[8],big^err[8]};
 wire [4:0] mag=big?outer:inner;
 wire [8:0] up={1'b0,pred}+{4'd0,mag};
 wire [8:0] dn={1'b0,pred}-{4'd0,mag};
 assign next_pred=err[8]?(dn[8]?8'd0:dn[7:0]):(up[8]?8'd255:up[7:0]);
 assign next_step=big?(&step?2'd3:step+1'b1):(|step?step-1'b1:2'd0);
endmodule


module tv_tune(input wire clk,tv,input wire [2:0] sid,input wire signed [5:0] tune,input wire [31:0] inc_sc,inc_rx,output wire [31:0] inc);
 // Constants rounded from P_HZ2INC_K. 6-bit signed fine tune in 2 kHz steps.
 reg [31:0] standard,offset,audio;
 reg signed [24:0] delta;
 always @(posedge clk) begin
   case(sid)
     3'd1:standard<=32'h11db6db7;
     3'd2:standard<=32'h15d34d35;
     3'd3:standard<=32'h17ced4ed;
     3'd4:standard<=32'h19cb2cb3;
     default:standard<=0;
   endcase
   delta<=tune*19'sh20821;
   offset<=standard+{{7{delta[24]}},delta};
   audio<=inc_sc+offset;
 end
 assign inc=(tv && sid!=0)?audio:inc_rx;
endmodule
