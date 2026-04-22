#!/usr/bin/env python3
"""
检查数据库工具
"""

import sqlite3
import os
import json

def check_database(db_path="data.db"):
    """详细检查数据库"""
    if not os.path.exists(db_path):
        print(f"❌ 数据库文件不存在: {db_path}")
        return
    
    print(f"📁 数据库文件: {db_path}")
    print(f"📏 文件大小: {os.path.getsize(db_path) / 1024:.1f} KB")
    print("=" * 60)
    
    try:
        conn = sqlite3.connect(db_path)
        cursor = conn.cursor()
        
        # 1. 获取所有表
        cursor.execute("SELECT name FROM sqlite_master WHERE type='table'")
        tables = [row[0] for row in cursor.fetchall()]
        
        if not tables:
            print("⚠️  数据库中没有表")
            return
        
        print(f"📊 发现 {len(tables)} 个表:")
        for table in tables:
            print(f"  - {table}")
        
        print("\n" + "=" * 60)
        
        # 2. 检查每个表的详细情况
        for table in tables:
            print(f"\n🔍 检查表: {table}")
            
            # 表结构
            cursor.execute(f"PRAGMA table_info({table})")
            columns = cursor.fetchall()
            print(f"  结构: {len(columns)} 列")
            for col in columns:
                col_id, col_name, col_type, notnull, default, pk = col
                print(f"    {col_id}. {col_name} ({col_type})", end="")
                if pk:
                    print(" [主键]", end="")
                if notnull:
                    print(" [非空]", end="")
                if default:
                    print(f" [默认: {default}]", end="")
                print()
            
            # 数据量
            cursor.execute(f"SELECT COUNT(*) FROM {table}")
            row_count = cursor.fetchone()[0]
            print(f"  数据量: {row_count} 行")
            
            if row_count > 0:
                # 样本数据
                cursor.execute(f"SELECT * FROM {table} LIMIT 3")
                rows = cursor.fetchall()
                column_names = [col[1] for col in columns]
                
                print(f"  样本数据 (前3行):")
                for i, row in enumerate(rows, 1):
                    row_dict = dict(zip(column_names, row))
                    # 简化显示
                    simplified = {}
                    for key, value in row_dict.items():
                        if isinstance(value, str) and len(value) > 50:
                            simplified[key] = value[:50] + "..."
                        elif isinstance(value, (dict, list)):
                            simplified[key] = str(type(value))
                        else:
                            simplified[key] = value
                    
                    print(f"    行{i}: {simplified}")
            
            print(f"  {'─' * 40}")
        
        conn.close()
        
        print("\n✅ 数据库检查完成")
        
    except Exception as e:
        print(f"❌ 检查数据库时出错: {e}")

def create_sample_table(db_path="data.db"):
    """创建一个示例表并插入数据"""
    try:
        conn = sqlite3.connect(db_path)
        cursor = conn.cursor()
        
        # 创建表
        cursor.execute('''
            CREATE TABLE IF NOT EXISTS website_data (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                url TEXT NOT NULL,
                title TEXT,
                content TEXT,
                status_code INTEGER,
                response_time REAL,
                timestamp DATETIME DEFAULT CURRENT_TIMESTAMP
            )
        ''')
        
        # 插入示例数据
        sample_data = [
            ("https://example.com", "示例网站", "这是一个示例网站的内容", 200, 1.2),
            ("https://google.com", "Google", "搜索首页", 200, 0.8),
            ("https://github.com", "GitHub", "代码托管平台", 200, 1.5),
        ]
        
        cursor.executemany('''
            INSERT INTO website_data (url, title, content, status_code, response_time)
            VALUES (?, ?, ?, ?, ?)
        ''', sample_data)
        
        conn.commit()
        conn.close()
        
        print("✅ 已创建示例表 'website_data' 并插入3条数据")
        
    except Exception as e:
        print(f"❌ 创建表示例失败: {e}")

def main():
    import argparse
    
    parser = argparse.ArgumentParser(description='数据库检查工具')
    parser.add_argument('--db', default='data.db', help='数据库路径')
    parser.add_argument('--create-sample', action='store_true', 
                       help='创建示例表')
    parser.add_argument('--list-tables', action='store_true',
                       help='只列出表名')
    
    args = parser.parse_args()
    
    if args.create_sample:
        create_sample_table(args.db)
        check_database(args.db)
    elif args.list_tables:
        conn = sqlite3.connect(args.db)
        cursor = conn.cursor()
        cursor.execute("SELECT name FROM sqlite_master WHERE type='table'")
        tables = [row[0] for row in cursor.fetchall()]
        print("数据库中的表:")
        for table in tables:
            print(f"  - {table}")
        conn.close()
    else:
        check_database(args.db)

if __name__ == "__main__":
    main()