#include <iostream>
#include <string>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <vector>

class SerialPort {
private:
    int fd;
    
public:
    SerialPort() : fd(-1) {}
    
    bool open(const std::string& port, int baudrate = B9600) {
        std::cout << "Trying to open serial port: " << port << std::endl;
        
        fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_SYNC);
        if (fd < 0) {
            std::cerr << "Error opening port " << port << ": " << strerror(errno) << std::endl;
            return false;
        }
        
        struct termios tty;
        memset(&tty, 0, sizeof tty);
        
        if (tcgetattr(fd, &tty) != 0) {
            std::cerr << "Error getting termios attributes: " << strerror(errno) << std::endl;
            close();
            return false;
        }
        
        // Установка скорости
        cfsetospeed(&tty, baudrate);
        cfsetispeed(&tty, baudrate);
        
        // Настройка порта для UART
        tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;     // 8-битные символы
        tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
        tty.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        tty.c_oflag &= ~OPOST;
        
        tty.c_cc[VMIN]  = 0;    // неблокирующее чтение
        tty.c_cc[VTIME] = 5;    // 0.5 секунды таймаут
        
        tty.c_cflag |= (CLOCAL | CREAD);  // включаем чтение
        tty.c_cflag &= ~PARENB;           // нет паритета
        tty.c_cflag &= ~CSTOPB;           // 1 стоп-бит
        tty.c_cflag &= ~CRTSCTS;          // отключаем hardware flow control
        
        if (tcsetattr(fd, TCSANOW, &tty) != 0) {
            std::cerr << "Error setting termios attributes: " << strerror(errno) << std::endl;
            close();
            return false;
        }
        
        // Очистка буфера
        tcflush(fd, TCIOFLUSH);
        usleep(1000000); // 1 секунда для инициализации
        
        std::cout << "Successfully opened serial port: " << port << std::endl;
        return true;
    }
    
    void write(char c) {
        if (fd >= 0) {
            ::write(fd, &c, 1);
            tcdrain(fd); // Ждем завершения передачи
        }
    }
    
    void close() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    
    bool isOpen() const {
        return fd >= 0;
    }
};

class RobotServer {
private:
    int server_fd, new_socket;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);
    SerialPort arduino;
    
public:
    RobotServer(int port) {
        // Подключение к Arduino через UART (GPIO)
        connectToArduino();
        
        // Создание TCP сокета
        if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
            perror("socket failed");
            exit(EXIT_FAILURE);
        }
        
        // Настройка опций сокета
        if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
            perror("setsockopt");
            exit(EXIT_FAILURE);
        }
        
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(port);
        
        // Привязка сокета к порту
        if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
            perror("bind failed");
            exit(EXIT_FAILURE);
        }
    }
    
    void connectToArduino() {
        std::cout << "Connecting to Arduino via OmegaBot board..." << std::endl;
        
        // Для OmegaBot обычно используется /dev/serial0 или /dev/ttyAMA0
        std::vector<std::string> uart_ports = {
            "/dev/serial0",  // Стандартный UART на Raspberry Pi
            "/dev/ttyAMA0",  // Альтернативное имя UART
            "/dev/ttyS0"     // Дополнительный вариант
        };
        
        for (const auto& port : uart_ports) {
            std::cout << "Trying UART port: " << port << std::endl;
            if (arduino.open(port)) {
                std::cout << "SUCCESS: Connected to Arduino via " << port << std::endl;
                
                // Тестовая команда
                arduino.write('S');
                std::cout << "Sent initialization command to Arduino" << std::endl;
                return;
            }
        }
        
        std::cout << "WARNING: Could not connect to Arduino via UART" << std::endl;
        std::cout << "Running in simulation mode" << std::endl;
    }
    
    void start() {
        // Прослушивание входящих подключений
        if (listen(server_fd, 3) < 0) {
            perror("listen");
            exit(EXIT_FAILURE);
        }
        
        std::cout << "=== Omega Bot Server Started ===" << std::endl;
        std::cout << "Listening on port: 8080" << std::endl;
        std::cout << "Arduino status: " << (arduino.isOpen() ? "CONNECTED via UART" : "DISCONNECTED") << std::endl;
        std::cout << "Available commands: FORWARD, BACKWARD, LEFT, RIGHT, STOP" << std::endl;
        std::cout << "=================================" << std::endl;
        
        while (true) {
            if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
                perror("accept");
                exit(EXIT_FAILURE);
            }
            
            handleClient(new_socket);
            close(new_socket);
        }
    }
    
private:
    void handleClient(int client_socket) {
        char buffer[1024] = {0};
        int valread;
        
        std::string welcome = "Omega Bot Controller - Arduino: " + 
                             std::string(arduino.isOpen() ? "CONNECTED" : "SIMULATION") + "\n";
        send(client_socket, welcome.c_str(), welcome.length(), 0);
        
        while ((valread = read(client_socket, buffer, 1024)) > 0) {
            std::string command(buffer, valread);
            command.erase(command.find_last_not_of(" \n\r\t") + 1);
            
            std::cout << "Command received: '" << command << "'" << std::endl;
            processCommand(command);
            
            std::string response = "OK: " + command + " [Arduino: " + 
                                 (arduino.isOpen() ? "CONNECTED" : "SIM") + "]\n";
            send(client_socket, response.c_str(), response.length(), 0);
            
            memset(buffer, 0, sizeof(buffer));
        }
    }
    
    void processCommand(const std::string& command) {
        char arduino_command = 'S';
        
        if (command == "FORWARD" || command == "F") {
            arduino_command = 'F';
            std::cout << ">>> MOVING FORWARD" << std::endl;
        }
        else if (command == "BACKWARD" || command == "B") {
            arduino_command = 'B';
            std::cout << ">>> MOVING BACKWARD" << std::endl;
        }
        else if (command == "LEFT" || command == "L") {
            arduino_command = 'L';
            std::cout << ">>> TURNING LEFT" << std::endl;
        }
        else if (command == "RIGHT" || command == "R") {
            arduino_command = 'R';
            std::cout << ">>> TURNING RIGHT" << std::endl;
        }
        else if (command == "STOP" || command == "S") {
            arduino_command = 'S';
            std::cout << ">>> STOPPING" << std::endl;
        }
        else {
            std::cout << "Unknown command: " << command << std::endl;
            return;
        }
        
        if (arduino.isOpen()) {
            arduino.write(arduino_command);
            std::cout << "Sent to Arduino: '" << arduino_command << "'" << std::endl;
        }
    }
};

int main() {
    std::cout << "Initializing Omega Bot Server..." << std::endl;
    std::cout << "Using UART connection via OmegaBot board" << std::endl;
    
    RobotServer server(8080);
    server.start();
    return 0;
}
