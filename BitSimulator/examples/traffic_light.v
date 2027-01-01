// A traffic light as a state machine: red for 5 clocks, green for 4, yellow for 2, then red again
module traffic_light (
    input  wire       clk,
    input  wire       rst,
    output wire       red,
    output wire       yellow,
    output wire       green,
    output reg  [2:0] time_left
);
    localparam RED = 2'd0, GREEN = 2'd1, YELLOW = 2'd2;
    reg [1:0] state;

    always @(posedge clk or posedge rst) begin
        if (rst) begin
            state     <= RED;
            time_left <= 5;
        end else if (time_left > 1) begin
            time_left <= time_left - 1;
        end else begin
            case (state)
                RED:     begin state <= GREEN;  time_left <= 4; end
                GREEN:   begin state <= YELLOW; time_left <= 2; end
                default: begin state <= RED;    time_left <= 5; end
            endcase
        end
    end

    // Exactly one light is on in every state
    assign red    = (state == RED);
    assign green  = (state == GREEN);
    assign yellow = (state == YELLOW);
endmodule
